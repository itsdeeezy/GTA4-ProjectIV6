/*
 * Copyright (c) 2022-2024, NVIDIA CORPORATION. All rights reserved.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL
 * THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 */
#include <atomic>
#include "pch.h"

#include "version.h"

#include "d3d9_lss.h"
#include "d3d9_surface.h"
#include "d3d9_texture.h"
#include "d3d9_cubetexture.h"
#include "d3d9_swapchain.h"
#include "swapchain_map.h"
#include "client_options.h"
#include "config/config.h"
#include "config/global_options.h"
#include "di_hook.h"
#include "log/log.h"
#include "remix_state.h"
#include "window.h"
#include "message_channels.h"

#include "util_bridge_assert.h"
#include "util_framesahead.h"
#include "util_bridge_state.h"
#include "util_common.h"
#include "util_devicecommand.h"
#include "util_modulecommand.h"
#include "util_filesys.h"
#include "util_hack_d3d_debug.h"
#include "util_messagechannel.h"
#include "util_seh.h"
#include "util_semaphore.h"

#include <assert.h>
#include <sstream>
#include <stdio.h>
#include <string>
#include <mutex>

using namespace bridge_util;

std::atomic<uintptr_t> D3dBaseIdFactory::id_counter = 1;
uintptr_t D3dBaseIdFactory::getNextId() {
  return id_counter++;
}

#if defined(_DEBUG) || defined(DEBUGOPT)

std::map<std::thread::id, std::atomic<size_t>> FunctionEntryExitLogger::s_counters;

FunctionEntryExitLogger::FunctionEntryExitLogger(const std::string functionName, void* thiz) {
  if (GlobalOptions::getLogApiCalls() || GlobalOptions::getLogAllCalls()) {
    
    std::string tabs = "";
    if (s_counters.count(std::this_thread::get_id()) == 0) {
      s_counters[std::this_thread::get_id()] = 0;
    }
    std::atomic<size_t>& counter = s_counters[std::this_thread::get_id()];
    for (int i = 0; i < counter; i++) {
      tabs.append("\t");
    }
    if (!GlobalOptions::getLogAllCalls()) {
      if (counter == 0) {
        _LogFunctionCall(functionName, thiz);
      }
    }
    else {
      _LogFunctionCall(tabs + functionName + " ENTRY", thiz);
    }
    counter++;
    m_functionName = functionName;
    m_thiz = thiz;
  }

}

FunctionEntryExitLogger::~FunctionEntryExitLogger() {
  if (GlobalOptions::getLogApiCalls() || GlobalOptions::getLogAllCalls()) {
    std::atomic<size_t>& counter = s_counters[std::this_thread::get_id()];
    counter--;
    if (!GlobalOptions::getLogAllCalls()) {
      return;
    }
    std::string tabs = "";
    for (int i = 0; i < counter; i++) {
      tabs.append("\t");
    }
    _LogFunctionCall(tabs + m_functionName + " EXIT", m_thiz);
  }
}

#endif

static bool gIsAttached = false;
Guid gUniqueIdentifier;
Process* gpServer = nullptr;
NamedSemaphore* gpPresent = nullptr;
ShadowMap gShadowMap;
std::mutex gShadowMapMutex;
std::mutex serverStartMutex;
SceneState gSceneState = WaitBeginScene;
std::chrono::steady_clock::time_point gTimeStart;
bool gbBridgeRunning = true;
std::string gRemixFolder = "";
std::mutex gSwapChainMapMutex;
SwapChainMap gSwapChainMap;

void PrintRecentCommandHistory() {
  // Log history of recent client side commands sent and received by the server
  Logger::info("Most recent Device Queue commands sent from Client");
  DeviceBridge::Command::print_writer_data_sent();
  Logger::info("Most recent Device Queue commands received by Server");
  DeviceBridge::Command::print_writer_data_received();
  Logger::info("Most recent Module Queue commands sent from Client");
  ModuleBridge::Command::print_writer_data_sent();
  Logger::info("Most recent Module Queue commands received by Server");
  ModuleBridge::Command::print_writer_data_received();
}

// Setup bridge exception handler if requested
void SetupExceptionHandler() {
  if (ClientOptions::getSetExceptionHandler()) {
    ExceptionHandler::get().init();
  }
}

static std::atomic<bool> gServerStarting { false };

void OnServerExited(Process const* process) {
  if (gServerStarting) {
    return;   // IV6: InitServer watches the start itself and gives the reason
  }
  Logger::err(format_string("The server ended with code 0x%08x.", process->exitCode()));
  BridgeState::setServerState(BridgeState::ProcessState::Exited);

  // Disable the bridge to terminate any ongoing processing
  gbBridgeRunning = false;
  // Notify the user that we have to shut down the bridge entirely because we don't have a renderer anymore
  if (BridgeState::getClientState() != BridgeState::ProcessState::DoneProcessing) {
    PrintRecentCommandHistory();
    Logger::errLogMessageBoxAndExit(logger_strings::BridgeClientClosing);
    std::abort();
  }

  const auto timeServerEnd = std::chrono::high_resolution_clock::now();
  std::stringstream uptimeSS;
  uptimeSS << "[Uptime] Server (estimated): ";
  uptimeSS <<
    std::chrono::duration_cast<std::chrono::seconds>(timeServerEnd - gTimeStart).count();
  uptimeSS << "s";
  Logger::info(uptimeSS.str());
}

// IV6: why the 64-bit renderer did not start, in words a player can act on
static const char* const kNoMemoryText =
  "Windows did not give the mod the memory it needs: about 200 MB at the start, about 1.5 GB in all.\n"
  "Switch the Windows page file on (Advanced system settings, Performance, Advanced, Virtual memory: let Windows manage it),\n"
  "keep some GB free on that drive, close other large programs and start the game again.";

static std::string startFailureText(const DWORD createError, const DWORD exitCode, const bool timedOut) {
  if (createError) {
    switch (createError) {
    case ERROR_NOT_ENOUGH_MEMORY:
    case ERROR_OUTOFMEMORY:
    case ERROR_NO_SYSTEM_RESOURCES:
    case ERROR_COMMITMENT_LIMIT:
      return kNoMemoryText;
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND:
      return "The file IV6Render64\\IV6Render64.exe is missing from the game's folder.\n"
             "Install the mod again. If the file disappears again, your antivirus removes it: allow it there.";
    case ERROR_ACCESS_DENIED:
    case ERROR_VIRUS_INFECTED:
    case ERROR_VIRUS_DELETED:
    case ERROR_ACCESS_DISABLED_BY_POLICY:
    case 4551: // ERROR_SYSTEM_INTEGRITY_POLICY_VIOLATION (Smart App Control)
      return "Windows or your antivirus does not let IV6Render64\\IV6Render64.exe start.\n"
             "Allow this file in your antivirus (or in Windows Security), then start the game again.";
    case ERROR_BAD_EXE_FORMAT:
    case ERROR_EXE_MACHINE_TYPE_MISMATCH:
      return "The file IV6Render64\\IV6Render64.exe is damaged, or this is a 32-bit Windows.\n"
             "The mod needs 64-bit Windows. Install the mod again.";
    default:
      return "Windows could not start IV6Render64\\IV6Render64.exe.";
    }
  }
  if (timedOut) {
    return "The 64-bit renderer started but gave no answer.\n"
           "Restart the PC, update the graphics driver and turn off overlays (recording and frame rate tools).";
  }
  switch (exitCode) {
  case 40:
    return "The files of the mod do not belong together: two versions are mixed.\nInstall the mod again and let it replace all files.";
  case 41:
    return "The file IV6Render64\\d3d9vk_x64.dll is missing or blocked.\nInstall the mod again. If the file disappears again, your antivirus removes it: allow it there.";
  case 42:
    return "Your graphics driver does not offer all of Vulkan 1.3 that this mod needs.\nInstall the newest driver for your graphics card from NVIDIA, AMD or Intel.\n"
           "If the driver is up to date, the graphics card is too old for the mod.";
  case 43:
    return "Vulkan is not installed on this PC (vulkan-1.dll is missing).\nInstall the newest driver for your graphics card from NVIDIA, AMD or Intel.";
  case 47:
    return "The file IV6Render64\\d3d9vk_x64_27.dll is missing or blocked, and your graphics driver needs it.\nInstall the mod again. If the file disappears again, your antivirus removes it: allow it there.";
  case 48:
  case 0xC0000017: // STATUS_NO_MEMORY
  case 0xC000012D: // STATUS_COMMITMENT_LIMIT
    return kNoMemoryText;
  default:
    return "The 64-bit renderer closed while starting.\nUpdate the graphics driver and turn off overlays (recording and frame rate tools).";
  }
}

bool gRender64Failed = false;   // IV6: the game draws with Windows' own Direct3D, see d3d9_bootstrap.cpp
static std::string gRefusedText;   // a message that waits until the game asks for Direct3D: none may be shown while Windows still loads files

static void goOnWithoutWinter() {
  BridgeState::setServerState(BridgeState::ProcessState::DoneProcessing);
  gbBridgeRunning = false;
  gRender64Failed = true;
  // the winter script and VIMinimap look at this and stay without winter: its textures and models need the 64-bit program's memory
  SetEnvironmentVariableA("IV6_WINTER_OFF", "1");
}
static std::string startFailureMessage(const DWORD createError, const DWORD exitCode, const bool timedOut) {
  return "Project IV6 Winter draws the game with a 64-bit program, and that program could not start.\n"
    "The game starts now without winter.\n\n"
    + startFailureText(createError, exitCode, timedOut)
    + format_string("\n\n(Start error %u, end code 0x%08X. Details are in the folder IV6_Logs: render64_game.log, render64_server.log)", createError, exitCode);
}
void showRefusedText() {
  if (!gRefusedText.empty()) {
    const std::string text = std::move(gRefusedText);
    gRefusedText.clear();
    Logger::errLogMessageBox(text);
  }
}

void InitServer() {
  std::lock_guard<std::mutex> guard(serverStartMutex);
  if (gpServer != nullptr || gRender64Failed) {
    return;
  }

  if (ClientOptions::getEnableDpiAwareness()) {
    static HINSTANCE shcore_dll = ::LoadLibraryA("shcore.dll");
    if (shcore_dll != NULL) {
      typedef HRESULT(WINAPI* PFN_SetProcessDpiAwareness)(int);
      if (PFN_SetProcessDpiAwareness SetProcessDpiAwarenessFn = (PFN_SetProcessDpiAwareness)::GetProcAddress(shcore_dll, "SetProcessDpiAwareness")) {
        constexpr int PROCESS_PER_MONITOR_DPI_AWARE = 2;
        SetProcessDpiAwarenessFn(PROCESS_PER_MONITOR_DPI_AWARE);
      } else {
        SetProcessDPIAware();
      }
    }
  }

  const std::string dir = gRemixFolder + "IV6Render64\\";
  const std::string exe = dir + "IV6Render64.exe";
  const DWORD limitMs = 1000 * bridge_util::Config::getOption<uint32_t>("startLimitSeconds", 60);
  gServerStarting = true;
  BridgeState::setServerState(BridgeState::ProcessState::Init);
  BridgeState::setClientState(BridgeState::ProcessState::Handshaking);

  // Up to three tries. The third leaves out Vulkan's implicit layers (overlays), the usual reason for a crash in here.
  constexpr int kTries = 3;
  DWORD createError = 0, exitCode = 0;
  bool timedOut = false, connected = false;
  uint32_t numSyn = 0;
  for (int attempt = 1; attempt <= kTries && !connected; attempt++) {
    const ULONGLONG t0 = GetTickCount64();
    const std::string command = format_string("\"%s\" %s %s %u %d", exe.c_str(), gUniqueIdentifier.toString().c_str(), BRIDGE_VERSION, GetCurrentProcessId(), attempt);
    Logger::info(format_string("Starting the 64-bit renderer, try %d: %s", attempt, command.c_str()));
    createError = exitCode = 0; timedOut = false;
    gpServer = new Process(exe.c_str(), command.c_str(), OnServerExited);
    if (!gpServer->started()) {
      createError = gpServer->createError();
      delete gpServer; gpServer = nullptr;
      if (attempt < kTries) Sleep(500);   // a virus scanner may hold the file for a moment
      continue;
    }
    // SYN carries its own number: a server started later counts on from it. If the last server ended before it took the
    // SYN, that one is still in the queue and serves the new server.
    if (numSyn == 0 || DeviceBridge::getWriterChannel().commands->isEmpty()) {
      ClientMessage { Commands::Bridge_Syn, (uintptr_t) numSyn };
      numSyn++;
    }
    flushAllBridgeWriters();
    while (true) {
      Result result;
      const Header header = DeviceBridge::getReaderChannel().commands->peek(result, 20);
      if (RESULT_SUCCESS(result) && header.command == Commands::Bridge_Ack) {
        connected = true;
        break;
      }
      if (gpServer->hasExited()) {
        exitCode = gpServer->exitCode();
        Logger::err(format_string("The server ended while starting, code %u (0x%08x), after %llu ms.", exitCode, exitCode, GetTickCount64() - t0));
        break;
      }
      if (GetTickCount64() - t0 > limitMs) {
        timedOut = true;
        Logger::err(format_string("The server gave no answer within %u ms.", limitMs));
        gpServer->kill();
        break;
      }
    }
    if (!connected && ((exitCode >= 40 && exitCode <= 43) || exitCode == 47)) {
      // a missing file or a driver that is too old: trying again changes nothing
      delete gpServer; gpServer = nullptr;
      break;
    }
    if (connected) {
      Logger::info(format_string("The 64-bit renderer answered after %llu ms, try %d.", GetTickCount64() - t0, attempt));
    } else {
      delete gpServer; gpServer = nullptr;
      if (exitCode == 48 && attempt < kTries) Sleep(1000);   // no memory: Windows may be making its page file larger right now
    }
  }
  if (!connected) {
    goOnWithoutWinter();
    Logger::errLogMessageBox(startFailureMessage(createError, exitCode, timedOut));
    return;
  }
  DeviceBridge::pop_front();
  BridgeState::setServerState(BridgeState::ProcessState::Handshaking);
  ClientMessage { Commands::Bridge_Continue };
  flushAllBridgeWriters();
  BridgeState::setClientState(BridgeState::ProcessState::Running);
  BridgeState::setServerState(BridgeState::ProcessState::Running);
  gServerStarting = false;

  if (GlobalOptions::getUseSharedHeap()) {
    SharedHeap::init();
  }
}

bool InitRemixFolder(HMODULE hinst) {
  if (!gRemixFolder.empty()) {
    return true;
  }

  DWORD len;
  std::string tmp(MAX_PATH, '\0');
  do {
    len = GetModuleFileNameA(hinst, tmp.data(), tmp.length());

    if (len > 0 && len < tmp.length()) {
      break;
    }

    tmp.resize(tmp.length() * 2);
  } while (true);

  // Trim filename
  while (len) {
    if (tmp[len] == '\\' || tmp[len] == '/') {
      tmp.resize(len + 1);
      break;
    }
    --len;
  }

  gRemixFolder = tmp;

  return true;
}

bool initFileSys(const HMODULE hModule) {
  const auto hModulePath = getModuleFilePath(hModule);
  bool bNeedToFindExecutable = hModulePath.extension().compare(".exe") != 0;
  fspath executablePath = "";
  if (bNeedToFindExecutable) {
    auto executablePathVec = createPathVec();
    if(GetModuleFileName(NULL,executablePathVec.data(), executablePathVec.size()) == 0) {
      Logger::err("Failed to find executable path!");
      return false;
    }
    executablePath = fspath(executablePathVec.data());
  }
  const auto exeDir = executablePath.parent_path();
  dxvk::util::RtxFileSys::init(exeDir.string());
  return true;
}

/*
 * Public exports needed for D3D
 */
extern "C" {

  HRESULT WINAPI Direct3DCreate9Ex(UINT SDKVersion, IDirect3D9Ex** ppDeviceEx) {
    return LssDirect3DCreate9Ex(SDKVersion, ppDeviceEx);
  }

  IDirect3D9* WINAPI Direct3DCreate9(UINT SDKVersion) {
    return LssDirect3DCreate9(SDKVersion);
  }

  DLLEXPORT int __stdcall D3DPERF_BeginEvent(D3DCOLOR col, LPCWSTR wszName) {
    return 0;
  }

  DLLEXPORT int __stdcall D3DPERF_EndEvent(void) {
    return 0;
  }

  DLLEXPORT void __stdcall D3DPERF_SetMarker(D3DCOLOR col, LPCWSTR wszName) {
  }

  DLLEXPORT void __stdcall D3DPERF_SetRegion(D3DCOLOR col, LPCWSTR wszName) {
  }

  DLLEXPORT BOOL __stdcall D3DPERF_QueryRepeatFrame(void) {
    return FALSE;
  }

  DLLEXPORT void __stdcall D3DPERF_SetOptions(DWORD dwOptions) {
  }

  DLLEXPORT DWORD __stdcall D3DPERF_GetStatus(void) {
    return 0;
  }

  DLLEXPORT void __stdcall DebugSetMute(void) {
  }

  DLLEXPORT int __stdcall DebugSetLevel(void) {
    return 0;
  }

  DLLEXPORT int __stdcall Direct3D9EnableMaximizedWindowedModeShim(UINT a) {
    return 0;
  }
}

bool RemixAttach(HMODULE hModule) {
  if (!gIsAttached) {
    // Sort out module/library handles
    if(!hModule) {
      const DWORD getHandleFlags = GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT;
      if (!GetModuleHandleEx(getHandleFlags, NULL, &hModule)) {
        Logger::err("Unable to find module handle...");
        return false;
      }
    }
    
    // Initialize options
    Config::init(Config::App::Client, hModule);
    GlobalOptions::init();

    // Find path of original executable to properly set up paths
    if (!initFileSys(hModule)) {
      Logger::err("Failed to initialize rtx filesystem!");
    }

    // Initialize logger
    Logger::init();

    // Setup Remix folder first hand
    if (!InitRemixFolder(hModule)) {
      Logger::err("Fatal: Unable to initialize Remix folder...");
      return false;
    }

    // IV6: no Remix menu, so the window procedure, DirectInput and mouse/keyboard functions of the game stay untouched.

    SetupExceptionHandler();

    // Identify yourself
    Logger::info("==================\nProject IV6 64-bit renderer, game side (b-bridge by gutbash, NVIDIA bridge-remix)\n==================");
    Logger::info(std::string("Version: ") + std::string(BRIDGE_VERSION));
    auto clientPath = getModuleFilePath();
    Logger::info(format_string("Loaded d3d9.dll from %s", clientPath.c_str()));

    // IV6: Windows may refuse the shared memory (page file off or full). Then our hooks stay, so that the player gets a message when the
    // game asks for Direct3D, and the game gets Windows' own. An exception out of DllMain would leave the hooks without their code.
    try {
      initModuleBridge();
      initDeviceBridge();
    } catch (const std::exception& e) {
      const auto* const refused = dynamic_cast<const SharedMemoryRefused*>(&e);
      Logger::err(format_string("The start is given up: %s.", e.what()));
      DeviceBridge::discard();
      ModuleBridge::discard();
      goOnWithoutWinter();
      gRefusedText = startFailureMessage(refused && refused->error ? refused->error : ERROR_NOT_ENOUGH_MEMORY, 0, false);
      return true;
    }

    gpPresent = new NamedSemaphore("Present", GlobalOptions::getPresentSemaphoreMaxFrames(),
                                   std::max<size_t>(GlobalOptions::getPresentSemaphoreMaxFrames() + 1, bridge_util::FramesAhead::kRoom))   /* IV6: was 0 = no frame ahead at all */;
    bridge_util::FramesAhead::get().start(GlobalOptions::getPresentSemaphoreMaxFrames());

    BridgeState::setClientState(BridgeState::ProcessState::Init);

    // Deprecated config options, will be removed in future versions!!!
    if (bridge_util::Config::isOptionDefined("client.shaderVersion")) {
      Logger::warn("[deprecated-config] 'client.shaderVersion' has been deprecated, please use d3d9.shaderModel in the dxvk.conf instead");
    }

    if (bridge_util::Config::isOptionDefined("client.maxActiveLights")) {
      Logger::warn("[deprecated-config] 'client.maxActiveLights' has been deprecated, please use d3d9.maxActiveLights in the dxvk.conf instead");
    }

#ifdef WITH_INJECTION
    void RemixDetach();
    atexit(RemixDetach);
#endif

    gIsAttached = true;
  }

  return true;
}

void RemixDetach() {
  if (gIsAttached) {
    BridgeState::setClientState(BridgeState::ProcessState::DoneProcessing);
    Logger::info("About to unload bridge client.");

    if (gpServer) {
      // Instruct the server to wrap things up and bail
      // Note that while we can queue up the command the semaphore doesn't work anymore at this point
      Logger::info("Sending Terminate command to server...");
      // Unregister exit callback handler first so we don't trigger it when exiting the server normally
      gpServer->UnregisterExitCallback();
      // Send Terminate command immediately before we clean up resources
      {
        ClientMessage { Commands::Bridge_Terminate };
      }

      const auto result = DeviceBridge::waitForCommandAndDiscard(Commands::Bridge_Ack,
                                                                  GlobalOptions::getCommandTimeout());
      if (RESULT_SUCCESS(result)) {
        Logger::info("Server notified that it has cleanly terminated. Cleaning up.");
      } else {
        Logger::err("Timeout waiting for clean server termination. Moving ahead anyway.");
      }

      delete gpServer;
    }

    PrintRecentCommandHistory();

    // Clean up resources
    delete gpPresent;

    Logger::info("Shutdown cleanup successful, exiting now!");
    BridgeState::setClientState(BridgeState::ProcessState::Exited);

    gIsAttached = false;
  }
}

/*
 * Direct3D9 Interface Implementation
 */

HRESULT LssDirect3DCreate9Ex(UINT SDKVersion, IDirect3D9Ex** ppDeviceEx) {
  if (!RemixAttach(NULL)) {
    return D3DERR_NOTAVAILABLE;
  }

  // A game may override client's exception handler when it was setup early.
  // Attempt to restore the exeption handler.
  SetupExceptionHandler();

  InitServer();
  if (gRender64Failed) {
    return D3DERR_NOTAVAILABLE;
  }
  (*ppDeviceEx) = new Direct3D9Ex_LSS((IDirect3D9Ex*) nullptr);
  return S_OK;
}

IDirect3D9* LssDirect3DCreate9(UINT SDKVersion) {
  if (!RemixAttach(NULL)) {
    return nullptr;
  }

  // A game may override client's exception handler when it was setup early.
  // Attempt to restore the exeption handler.
  SetupExceptionHandler();

  InitServer();
  return gRender64Failed ? nullptr : new Direct3D9Ex_LSS((IDirect3D9*) nullptr);
}
