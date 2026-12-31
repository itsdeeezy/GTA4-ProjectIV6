/*
 * IV6: which of the two DXVK files the 64-bit program loads.
 *
 * DXVK 3.x is the normal one. Its release notes (3.0, "RDNA1/2 on Windows") tell owners of AMD's RX 5000 and RX 6000 cards to stay with 2.x:
 * AMD's Windows driver for them only offers the old way of binding, and 3.x is very slow with it. On Linux (Wine, Proton) that is not so.
 *
 * 2.7.1 also goes to every card, whoever made it, whose driver offers Vulkan 1.3 but not 1.4, or lacks one of the extensions 3.0.2 cannot do
 * without and 2.7.1 can. Both ask for 1.3 as the lowest number (DxvkVulkanApiVersion in both sources), the extensions make the difference.
 * This is only the first guess: main.cpp takes the other file when the first one finds no card it can use.
 */
#pragma once
#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace iv6 {
  struct Card {
    bool found = false;
    uint32_t vendor = 0, device = 0, api = 0, driver = 0, type = 0;
    std::string name;
    std::string lacks;     // extensions DXVK 3.0.2 needs, 2.7.1 not, and the driver does not have
  };
  constexpr uint32_t kVulkan13 = (1u << 22) | (3u << 12), kVulkan14 = (1u << 22) | (4u << 12);

  // The one DXVK takes: a separate card before one inside the processor. One below Vulkan 1.3 is passed over by both DXVKs. The smaller the better.
  inline int rankOf(uint32_t type, uint32_t api) {
    return (type == 2 ? 0 : type == 1 ? 1 : type == 3 ? 2 : 3) + (api < kVulkan13 ? 4 : 0);
  }

  // AMD's graphics chips of the RX 5000 and RX 6000 families, workstation and laptop versions and the ones inside processors included.
  // Checked against the list AMD keeps in libdrm (data/amdgpu.ids).
  inline bool isRx5000Or6000(uint32_t vendor, uint32_t d) {
    if (vendor != 0x1002)
      return false;
    return (d >= 0x7310 && d <= 0x731F)   // Navi 10: RX 5600, 5700
        || (d >= 0x7340 && d <= 0x734F)   // Navi 14: RX 5300, 5500
        || (d >= 0x7360 && d <= 0x7367)   // Navi 12: Pro 5600M
        || (d >= 0x73A0 && d <= 0x73BF)   // Navi 21: RX 6800, 6900, 6950
        || (d >= 0x73C0 && d <= 0x73DF)   // Navi 22: RX 6700, 6750, 6800M
        || (d >= 0x73E0 && d <= 0x73FF)   // Navi 23: RX 6600, 6650
        || (d >= 0x7420 && d <= 0x743F)   // Navi 24: RX 6300, 6400, 6500
        || d == 0x163F || d == 0x1435     // Steam Deck with Windows
        || d == 0x1681                    // Radeon 660M, 680M
        || d == 0x164E || d == 0x13C0     // inside Ryzen 7000 and 9000 desktop processors
        || d == 0x1506;                   // Radeon 610M
  }

  struct Choice {
    bool old = false;      // DXVK 2.7
    std::string why;
  };
  // word: server.renderer in render64.conf
  inline Choice chooseRenderer(std::string word, const Card& card, bool wine) {
    word.erase(std::remove_if(word.begin(), word.end(), [](char c) { return c == ' ' || c == '\t' || c == '"' || c == '\r'; }), word.end());
    if (word.rfind("2.7", 0) == 0)
      return { true, "render64.conf asks for it" };
    if (word.rfind("3.0", 0) == 0)
      return { false, "render64.conf asks for it" };
    if (card.found && card.api >= kVulkan13 && !card.lacks.empty())
      return { true, "the driver lacks " + card.lacks + ", which DXVK 3.0 needs" };
    if (card.found && card.api >= kVulkan13 && card.api < kVulkan14)
      return { true, "the driver offers Vulkan 1.3, not 1.4" };
    if (card.found && isRx5000Or6000(card.vendor, card.device)) {
      if (wine)
        return { false, "an AMD RX 5000/6000, but on Linux, where 3.0 is not slow" };
      return { true, "an AMD RX 5000/6000, for which DXVK's makers advise against 3.x" };
    }
    return { false, "the normal one" };
  }

  // In the driver's order where the rank is the same. No layers, no instance extensions, no device.
  inline Card findCard(HMODULE vulkan) {
    struct App { uint32_t sType; const void* next; const char* name; uint32_t version; const char* engine; uint32_t engineVersion, api; };
    struct Info { uint32_t sType; const void* next; uint32_t flags; const App* app; uint32_t layers; const char* const* layerNames; uint32_t exts; const char* const* extNames; };
    typedef int32_t (WINAPI* Create)(const Info*, const void*, void**);
    typedef void (WINAPI* Destroy)(void*, const void*);
    typedef int32_t (WINAPI* List)(void*, uint32_t*, void**);
    typedef void (WINAPI* Ask)(void*, void*);
    typedef int32_t (WINAPI* Exts)(void*, const char*, uint32_t*, void*);
    Card best;
    const auto create = (Create) GetProcAddress(vulkan, "vkCreateInstance");
    const auto destroy = (Destroy) GetProcAddress(vulkan, "vkDestroyInstance");
    const auto list = (List) GetProcAddress(vulkan, "vkEnumeratePhysicalDevices");
    const auto ask = (Ask) GetProcAddress(vulkan, "vkGetPhysicalDeviceProperties");
    const auto exts = (Exts) GetProcAddress(vulkan, "vkEnumerateDeviceExtensionProperties");
    if (!create || !destroy || !list || !ask)
      return best;
    App app = { 0, nullptr, "IV6Render64", 1, "", 0, (1u << 22) | (1u << 12) };
    Info info = { 1, nullptr, 0, &app, 0, nullptr, 0, nullptr };
    void* instance = nullptr;
    if (create(&info, nullptr, &instance) != 0 || !instance)
      return best;
    void* cards[16] = {};
    uint32_t count = 16;
    const int32_t got = list(instance, &count, cards);
    if (got == 0 || got == 5) {      // 5: there are more than sixteen
      int bestRank = 9;
      void* chosen = nullptr;
      for (uint32_t i = 0; i < count && i < 16; i++) {
        alignas(8) uint8_t raw[4096] = {};      // VkPhysicalDeviceProperties has 824 bytes
        ask(cards[i], raw);
        uint32_t head[5];
        memcpy(head, raw, sizeof(head));        // api, driver, vendor, device, type
        const int rank = rankOf(head[4], head[0]);
        if (rank >= bestRank)
          continue;
        bestRank = rank;
        chosen = cards[i];
        char name[257] = {};
        memcpy(name, raw + sizeof(head), 256);
        best = { true, head[2], head[3], head[0], head[1], head[4], name, {} };
      }
      struct Ext { char name[256]; uint32_t version; };
      uint32_t n = 0;
      if (chosen && exts && exts(chosen, nullptr, &n, nullptr) == 0 && n) {
        std::vector<Ext> all(n);
        if (exts(chosen, nullptr, &n, all.data()) == 0) {
          for (const char* need : { "VK_KHR_maintenance6", "VK_KHR_load_store_op_none", "VK_EXT_depth_clip_enable" }) {
            if (std::none_of(all.begin(), all.begin() + n, [&](const Ext& e) { return strcmp(e.name, need) == 0; }))
              best.lacks += (best.lacks.empty() ? "" : ", ") + std::string(need);
          }
        }
      }
    }
    destroy(instance, nullptr);
    return best;
  }

  inline Card findCardSafely(HMODULE vulkan) {      // a broken driver must not end the start here: DXVK's own message comes later
    struct Caller {
      static bool run(HMODULE v, Card* c) {
        __try {
          fill(v, c);
          return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
          return false;
        }
      }
      static void fill(HMODULE v, Card* c) { *c = findCard(v); }
    };
    Card c;
    if (!Caller::run(vulkan, &c))
      c.found = false;
    return c;
  }
}
