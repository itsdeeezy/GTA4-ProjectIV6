// Included inside CSettings. Optional x86 C exports, no shared CRT objects or stored pointers.
static FARPROC IV6MenuExport(const char* name)
{
    auto module = GetModuleHandleW(L"VIMinimap.asi");
    return module ? GetProcAddress(module, name) : nullptr;
}

struct IV6Description
{
    int32_t row = -1;
    std::string body, extra, note;
    const wchar_t* video = nullptr;
};

static bool OfferIV6Hint(const IV6Description& hint)
{
    if (!currentScreen)
        return false;
    const auto host = *currentScreen;
    if (host != 0 && host != 5 && host != 7 && host != 8 && host != 49 && host != 71 && host != 72)
        return false;
    using Offer = int(__cdecl*)(int, int, int, int, float, int, const wchar_t*, const wchar_t*, const wchar_t*);
    auto offer = reinterpret_cast<Offer>(IV6MenuExport("IV6MenuHintV1"));
    if (!offer)
        return false;

    // Send the actual owner even on empty rows, category focus and modal frames.
    const auto root = TabOfScreen(host);
    const auto logical = GetLogicalScreen(host);
    float split = 0.0f;
    if (auto categories = GetActiveCategories(); categories && !categories->ownRows && layoutMenu && layoutMenu == GetMenu())
        split = bodyPosition[0] + sidebarWidth;
    if (!hint.video && hint.body.empty() && hint.extra.empty() && hint.note.empty())
        return offer(host, root, logical, -1, split, categoryFocus, L"", L"", L"") != 0;
    auto& options = screens[host].options;
    if (!options.data || hint.row < 0 || hint.row >= options.count)
        return false;
    auto title = FromGameText(RowText(options.data[hint.row]).c_str());
    auto body = hint.video ? FromGameText(hint.video) : hint.body;
    if (!hint.extra.empty())
        body += (body.empty() ? "" : "\n\n") + hint.extra;
    return offer(host, root, logical, hint.row, split, categoryFocus, asi_settings::text::Widen(title).c_str(),
        asi_settings::text::Widen(body).c_str(), asi_settings::text::Widen(hint.note).c_str()) != 0;
}

// The two native Controls children bypass Page::parentRow. Remember only a direct
// departure and consume it on the matching return, using the menu's existing row selection.
static inline int32_t iv6Child = -1, iv6Row = -1;
static void IV6ControlsTransition(int32_t screen, int32_t& row)
{
    auto child = std::exchange(iv6Child, -1);
    if (!currentScreen || activePage != -1 || legacyExecutable)
        return;
    if (*currentScreen == 5 && (screen == 71 || screen == 72))
    {
        // Query on departure. A native child can run without the IV6 pause pass.
        auto enabled = reinterpret_cast<int(__cdecl*)()>(IV6MenuExport("IV6ControlsReturnV1"));
        if (!enabled || !enabled() || !GetMenu())
            return;
        iv6Child = screen;
        iv6Row = CMenu::getSelectedItem();
    }
    else if (child != -1 && *currentScreen == child && screen == 5 && iv6Row >= 0 &&
             iv6Row < screens[5].options.count && pendingSelection == -2)
    {
        row = pendingSelection = iv6Row;
    }
}
