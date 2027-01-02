/********************************************************************************
 * File: main.cpp
 * Author: ppkantorski
 * Description: 
 *   This file contains the main program logic for the Ultrahand Overlay project,
 *   an overlay executor designed for versatile crafting and management of overlays.
 *   It defines various functions, menu structures, and interaction logic to
 *   facilitate the seamless execution and customization of overlays within the project.
 * 
 *   Key Features:
 *   - Dynamic overlay loading and execution.
 *   - Integration with menu systems and submenus.
 *   - Configuration options through INI files.
 *   - Toggles for enabling/disabling specific commands.
 * 
 *   For the latest updates and contributions, visit the project's GitHub repository.
 *   (GitHub Repository: https://github.com/ppkantorski/Ultrahand-Overlay)
 * 
 *   Note: Please be aware that this notice cannot be altered or removed. It is a part
 *   of the project's documentation and must remain intact.
 *
 *  Licensed under GPLv2
 *  Copyright (c) 2023-2027 ppkantorski
 ********************************************************************************/

#define NDEBUG
#define STBTT_STATIC
#define TESLA_INIT_IMPL

#include <exception_wrap.hpp> // must be declared in main
#include <ultra.hpp>
#include <tesla.hpp>
#include <utils.hpp>
#include <set>
#if USING_LIVE_LOGGING_DIRECTIVE
#include <malloc.h> // mallinfo (selection overlay heap report)
#endif


using namespace ult;

// Memory ordering constants for cleaner syntax
constexpr auto acquire = std::memory_order_acquire;
constexpr auto acq_rel = std::memory_order_acq_rel;
constexpr auto release = std::memory_order_release;

//static std::mutex transitionMutex;


// Placeholder replacement
constexpr std::string_view valuePlaceholder = "{value}";
constexpr std::string_view indexPlaceholder = "{index}";
constexpr size_t valuePlaceholderLength = valuePlaceholder.size();
constexpr size_t indexPlaceholderLength = indexPlaceholder.size();

static std::string selectedPackage; // for package forwarders
static std::string nextToggleState;

// Page cursor memory: remembers where the user was on each page/tab
static std::string mainMenuLeftItem;  // cursor for the left tab (overlays or packages)
static std::string mainMenuRightItem; // cursor for the right tab
static float mainMenuLeftOffset = -1.0f, mainMenuRightOffset = -1.0f;   // their scroll positions

// An overlay / package's settings: its item ([0]), then where the cursor goes if that's gone from
// its list on the way back (hidden or unhidden): the first still listed of the item above it in its
// list, the one below, that list's Hidden tab. Set by the settings key, taken by
// SettingsMenu::swapBackToMain.
static std::vector<std::string> settingsReturnFallbacks;
static std::vector<std::string> jumpItemFallbacks;   // for the next main menu built
// Per-nesting-level page cursors for PackageMenu: .first = left page, .second = right page
static std::vector<std::pair<std::string,std::string>> pkgPageCursors;
// Matching scroll positions in whole pixels, two per nesting level (left, right page);
// kNoPageOffset means none. u32 so it shares the vector<u32> code already in the binary.
// Not trimmed with the cursors: an offset is only applied together with a cursor saved at
// the same time, and a fresh level has an empty cursor.
static constexpr u32 kNoPageOffset = ~0u;
static std::vector<u32> pkgPageOffsets;
static inline u32   toPageOffset(float offset) { return static_cast<u32>(offset + 0.5f); }
static inline float fromPageOffset(u32 offset) { return offset == kNoPageOffset ? -1.0f : static_cast<float>(offset); }

// Mirrors of the currently-active PackageMenu's navigation context, refreshed every time
// PackageMenu::createUI() runs (see below). Read by captureOpenReturnContext() to snapshot
// exactly where we are when the "open" package command launches an external overlay.
static std::string lastOpenDropdownSection;
static std::string lastOpenCurrentPage;
static std::string lastOpenPackageName;
static std::string lastOpenPageHeader;
static size_t lastOpenNestedLayer = 0;

// Overlay booleans
static bool returningToMain = false;
static bool returningToHiddenMain = false;
static bool returningToSettings = false;
static bool returningToPackage = false;
static bool returningToSubPackage = false;
static bool returningToSelectionMenu = false;
static bool themeWasChanged = false;

static bool wasInHiddenMode = false;
static bool inPackageMenu = false;
static bool inSubPackageMenu = false;
static bool inScriptMenu = false;
static bool inSelectionMenu = false;


static bool freshSpawn = true;
static bool reloadMenu = false;
static bool reloadMenu2 = false;
static bool triggerMenuReload = false;
static bool triggerMenuReload2 = false;


static size_t nestedMenuCount = 0;

// Command mode globals
static const std::array<std::string_view, 3> commandRAMSizes = {DEFAULT_STR, "4", "8"};
static const std::array<std::string_view, 11> commandModes = {DEFAULT_STR, HOLD_STR, SLOT_STR, TOGGLE_STR, OPTION_STR, FORWARDER_STR, TEXT_STR, TABLE_STR, TRACKBAR_STR, STEP_TRACKBAR_STR, NAMED_STEP_TRACKBAR_STR};
static const std::array<std::string_view, 6> commandGroupings = {DEFAULT_STR, "split", "split2", "split3", "split4", "split5"};

constexpr std::string_view SYSTEM_PATTERN = ";system=";
constexpr std::string_view RAM_SIZE_GB_PATTERN = ";ram_size_gb=";
constexpr std::string_view DEVICE_STATE_PATTERN = ";device_state=";
constexpr std::string_view HOS_VERSION_PATTERN = ";hos_version=";
constexpr std::string_view AMS_VERSION_PATTERN = ";ams_version=";
constexpr std::string_view MODE_PATTERN = ";mode=";
constexpr std::string_view GROUPING_PATTERN = ";grouping=";
constexpr std::string_view FOOTER_PATTERN = ";footer=";
constexpr std::string_view FOOTER_HIGHLIGHT_PATTERN = ";footer_highlight=";
constexpr std::string_view FOOTER_COLOR_PATTERN = ";footer_color="; // hex, e.g. "#RRGGBB", "RRGGBB" or "#RGB"
constexpr std::string_view TEXT_COLOR_PATTERN = ";text_color="; // hex, e.g. "#RRGGBB", "RRGGBB" or "#RGB"
constexpr std::string_view HOLD_PATTERN = ";hold=";

constexpr std::string_view VISIBILITY_CONDITION_PATTERN = ";visibility_condition=";
constexpr std::string_view TOGGLE_STATE_CONDITION_PATTERN = ";toggle_state_condition=";

constexpr std::string_view MINI_PATTERN = ";mini=";
constexpr std::string_view SELECTION_MINI_PATTERN = ";selection_mini=";

// Toggle option patterns
constexpr std::string_view PROGRESS_PATTERN = ";progress=";

// Table option patterns
constexpr std::string_view POLLING_PATTERN = ";polling=";
constexpr std::string_view SCROLLABLE_PATTERN = ";scrollable=";
constexpr std::string_view TOP_PIVOT_PATTERN = ";top_pivot=";
constexpr std::string_view BOTTOM_PIVOT_PATTERN = ";bottom_pivot=";
constexpr std::string_view BACKGROUND_PATTERN = ";background="; // true or false
constexpr std::string_view BG_COLOR_PATTERN = ";bg_color="; // hex, e.g. "#RRGGBB", "RRGGBB" or "#RGB"
constexpr std::string_view BORDER_PATTERN = ";border="; // true or false
constexpr std::string_view HEADER_INDENT_PATTERN = ";header_indent="; // true or false
constexpr std::string_view HEADER_PATTERN = ";header="; // true: the table counts as a header (default false)
constexpr std::string_view ALIGNMENT_PATTERN = ";alignment=";
constexpr std::string_view WRAPPING_MODE_PATTERN = ";wrapping_mode="; // "none", "char", "word", "auto" (auto = char for CJK text, word otherwise)
constexpr std::string_view WRAPPING_INDENT_PATTERN = ";wrapping_indent="; // true or false
constexpr std::string_view START_GAP_PATTERN =";start_gap=";
constexpr std::string_view END_GAP_PATTERN =";end_gap=";
constexpr std::string_view END_GAP_PATTERN_ALIAS =";gap=";
constexpr std::string_view OFFSET_PATTERN = ";offset=";
constexpr std::string_view SPACING_PATTERN = ";spacing=";
constexpr std::string_view INFO_TEXT_COLOR_PATTERN = ";info_text_color=";
constexpr std::string_view SECTION_TEXT_COLOR_PATTERN = ";section_text_color=";

// Trackbar option patterns
constexpr std::string_view MIN_VALUE_PATTERN = ";min_value=";
constexpr std::string_view MAX_VALUE_PATTERN = ";max_value=";
constexpr std::string_view STEPS_PATTERN = ";steps=";
constexpr std::string_view UNITS_PATTERN = ";units=";
constexpr std::string_view UNLOCKED_PATTERN = ";unlocked=";
constexpr std::string_view ON_EVERY_TICK_PATTERN = ";on_every_tick=";
constexpr std::string_view VALUE_PATTERN = ";value=";   // a track bar's starting value (placeholders)
constexpr std::string_view ICON_PATTERN = ";icon=";     // a track bar's icon (a glyph or a symbol placeholder)
constexpr std::string_view SHOW_LABEL_PATTERN = ";show_label=";   // false: a track bar without label / value


constexpr size_t SYSTEM_PATTERN_LEN = SYSTEM_PATTERN.size();
constexpr size_t RAM_SIZE_GB_PATTERN_LEN = RAM_SIZE_GB_PATTERN.size();
constexpr size_t DEVICE_STATE_PATTERN_LEN = DEVICE_STATE_PATTERN.size();
constexpr size_t HOS_VERSION_PATTERN_LEN = HOS_VERSION_PATTERN.size();
constexpr size_t AMS_VERSION_PATTERN_LEN = AMS_VERSION_PATTERN.size();
constexpr size_t MODE_PATTERN_LEN = MODE_PATTERN.size();
constexpr size_t GROUPING_PATTERN_LEN = GROUPING_PATTERN.size();
constexpr size_t FOOTER_PATTERN_LEN = FOOTER_PATTERN.size();
constexpr size_t FOOTER_HIGHLIGHT_PATTERN_LEN = FOOTER_HIGHLIGHT_PATTERN.size();
constexpr size_t FOOTER_COLOR_PATTERN_LEN = FOOTER_COLOR_PATTERN.size();
constexpr size_t TEXT_COLOR_PATTERN_LEN = TEXT_COLOR_PATTERN.size();
constexpr size_t HOLD_PATTERN_LEN = HOLD_PATTERN.size();
constexpr size_t VISIBILITY_CONDITION_PATTERN_LEN = VISIBILITY_CONDITION_PATTERN.size();
constexpr size_t TOGGLE_STATE_CONDITION_PATTERN_LEN = TOGGLE_STATE_CONDITION_PATTERN.size();
constexpr size_t MINI_PATTERN_LEN = MINI_PATTERN.size();
constexpr size_t SELECTION_MINI_PATTERN_LEN = SELECTION_MINI_PATTERN.size();
constexpr size_t PROGRESS_PATTERN_LEN = PROGRESS_PATTERN.size();
constexpr size_t POLLING_PATTERN_LEN = POLLING_PATTERN.size();
constexpr size_t SCROLLABLE_PATTERN_LEN = SCROLLABLE_PATTERN.size();
constexpr size_t TOP_PIVOT_PATTERN_LEN = TOP_PIVOT_PATTERN.size();
constexpr size_t BOTTOM_PIVOT_PATTERN_LEN = BOTTOM_PIVOT_PATTERN.size();
constexpr size_t BACKGROUND_PATTERN_LEN = BACKGROUND_PATTERN.size();
constexpr size_t BG_COLOR_PATTERN_LEN = BG_COLOR_PATTERN.size();
constexpr size_t BORDER_PATTERN_LEN = BORDER_PATTERN.size();
constexpr size_t HEADER_INDENT_PATTERN_LEN = HEADER_INDENT_PATTERN.size();
constexpr size_t START_GAP_PATTERN_LEN = START_GAP_PATTERN.size();
constexpr size_t END_GAP_PATTERN_LEN = END_GAP_PATTERN.size();
constexpr size_t END_GAP_PATTERN_ALIAS_LEN = END_GAP_PATTERN_ALIAS.size();
constexpr size_t OFFSET_PATTERN_LEN = OFFSET_PATTERN.size();
constexpr size_t SPACING_PATTERN_LEN = SPACING_PATTERN.size();
constexpr size_t SECTION_TEXT_COLOR_PATTERN_LEN = SECTION_TEXT_COLOR_PATTERN.size();
constexpr size_t INFO_TEXT_COLOR_PATTERN_LEN = INFO_TEXT_COLOR_PATTERN.size();
constexpr size_t ALIGNMENT_PATTERN_LEN = ALIGNMENT_PATTERN.size();
constexpr size_t WRAPPING_MODE_PATTERN_LEN = WRAPPING_MODE_PATTERN.size();
constexpr size_t WRAPPING_INDENT_PATTERN_LEN = WRAPPING_INDENT_PATTERN.size();
constexpr size_t MIN_VALUE_PATTERN_LEN = MIN_VALUE_PATTERN.size();
constexpr size_t MAX_VALUE_PATTERN_LEN = MAX_VALUE_PATTERN.size();
constexpr size_t UNITS_PATTERN_LEN = UNITS_PATTERN.size();
constexpr size_t STEPS_PATTERN_LEN = STEPS_PATTERN.size();
constexpr size_t UNLOCKED_PATTERN_LEN = UNLOCKED_PATTERN.size();
constexpr size_t ON_EVERY_TICK_PATTERN_LEN = ON_EVERY_TICK_PATTERN.size();
constexpr size_t VALUE_PATTERN_LEN = VALUE_PATTERN.size();
constexpr size_t ICON_PATTERN_LEN = ICON_PATTERN.size();
static const size_t TRUE_STR_LEN = TRUE_STR.length();
static const size_t FALSE_STR_LEN = FALSE_STR.length();


static std::string currentMenu = OVERLAYS_STR;
static std::string lastPackageMenu;

static std::string lastMenu;
static std::string lastMenuMode;

// Scroll memory (tsl::Gui::pageKey): one key from up to three strings (FNV-1a, a 0 byte between them)
[[gnu::noinline]] static size_t pageKeyOf(std::string_view a, std::string_view b = {}, std::string_view c = {}) {
    u64 h = 0xcbf29ce484222325ULL;
    for (const std::string_view s : { a, b, c }) {
        for (const unsigned char ch : s) h = (h ^ ch) * 0x100000001b3ULL;
        h *= 0x100000001b3ULL;
    }
    return h;
}

static std::string lastKeyName;
static bool hideUserGuide = false;
// Main menu pages (Settings > Menu): Single Page (only the first page: the overlays, or the packages
// with Page Swap), Inline Packages (the packages under the overlays; the second page holds the root
// package's commands), Root Package First (its commands above the packages; locked while inline)
static bool useSinglePage = false;
static bool useInlinePackages = false;
static bool useRootPackageFirst = false;
static bool singlePageReturn = false;   // Single Page: a launched / restored package picked the page to return to

// A folder in the packages folder that isn't a package: a "." one, or "lang" (the root package's
// translations)
static bool isNotPackageFolder(const char* name) {
    return name[0] == '.' || strcmp(name, "lang") == 0;
}

// An overlay's / package's item text: the star when starred, its name, then "?" and its id (the
// overlay's file, the package's folder; the tag isn't drawn)
[[gnu::noinline]] static std::string listItemText(bool starred, const std::string& name, const std::string& id) {
    std::string text;
    text.reserve((starred ? STAR_SYMBOL.size() + 2 : 0) + name.size() + 1 + id.size());
    if (starred) {
        text = STAR_SYMBOL;
        text += "  ";
    }
    text += name;
    text += '?';
    text += id;
    return text;
}

// The installed packages' folders, listed once per fileInfoEpoch (as ListInfoCache keeps their
// headers): swapping pages, or the overlays page with Inline Packages, doesn't list the folder
// again. A command (start and end) or hiding the overlay lists it afresh. Main thread only.
static const std::vector<std::string>& packageFolders() {
    static std::vector<std::string> folders;
    static u32 listedEpoch = 0;
    static bool listed = false;
    const u32 epoch = fileInfoEpoch.load(std::memory_order_acquire);
    if (!listed || epoch != listedEpoch) {
        listed = true;
        listedEpoch = epoch;
        createDirectory(PACKAGE_PATH);
        if (!isFile(PACKAGES_INI_FILEPATH)) {
            if (FILE* createFile = fopen(PACKAGES_INI_FILEPATH.c_str(), "w")) fclose(createFile);
        }
        folders = getSubdirectories(PACKAGE_PATH);
        folders.erase(std::remove_if(folders.begin(), folders.end(),
                                     [](const std::string& name) { return isNotPackageFolder(name.c_str()); }),
                      folders.end());
    }
    return folders;
}

// A package besides the root one is installed
static bool hasInstalledPackages() {
    return !packageFolders().empty();
}

// The root package has a section ("[...]" line) at all: an empty one draws nothing. Read again only
// when the file changes (its time and size).
static bool rootPackageHasSections() {
    static time_t s_mtime = -1;
    static off_t s_size = -1;
    static bool s_has = false;
    struct stat st;
    const std::string path = PACKAGE_PATH + PACKAGE_FILENAME;
    if (stat(path.c_str(), &st) != 0) return false;
    if (st.st_mtime == s_mtime && st.st_size == s_size) return s_has;
    s_mtime = st.st_mtime;
    s_size = st.st_size;
    s_has = false;
    if (FILE* f = fopen(path.c_str(), "r")) {
        char line[1024];   // (as loadOptionsFromIni reads it: "[name]", the whole line)
        while (!s_has && fgets(line, sizeof(line), f)) {
            size_t len = strlen(line);
            while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) --len;
            s_has = len > 2 && line[0] == '[' && line[len - 1] == ']';
        }
        fclose(f);
    }
    return s_has;
}

// The packages list shows something: a package that isn't hidden, or with hidden ones shown, the
// Hidden tab (packages.ini is read only with Show Hidden off)
static bool packagesListed() {
    const std::vector<std::string>& folders = packageFolders();
    if (folders.empty()) return false;
    if (!hideHidden) return true;          // all hidden: their Hidden tab
    auto packagesIniData = getParsedDataFromIniFile(PACKAGES_INI_FILEPATH);
    for (const auto& name : folders) {
        const auto it = packagesIniData.find(name);
        if (it == packagesIniData.end()) return true;
        const auto hide = it->second.find(HIDE_STR);
        if (hide == it->second.end() || hide->second != TRUE_STR) return true;
    }
    return false;
}

// The packages page has something on it: the root package's sections, or (not inline) the
// packages list. Without, there is no second page.
static bool packagesPageHasContent() {
    return rootPackageHasSections() || (!useInlinePackages && packagesListed());
}

// The package whose lang/<language>.json is in the translation cache (empty: none)
static std::string translatedPackagePath;
static std::string packageLangCode;   // Ultrahand's language (read once; cleared when it changes)

// lang/<language>.json in the packages and overlays folders, read once (no folder: empty, no cost):
// the root package's items and the packages' names, and the overlays' names. Never "Ultrahand",
// the logo.
static std::unordered_map<std::string, std::string> rootTranslations, overlayTranslations;
static bool listTranslationsRead = false;

static void readListTranslations() {
    if (listTranslationsRead) return;
    listTranslationsRead = true;
    if (packageLangCode.empty()) {
        packageLangCode = parseValueFromIniSection(ULTRAHAND_CONFIG_INI_PATH, ULTRAHAND_PROJECT_NAME, DEFAULT_LANG_STR);
        if (packageLangCode.empty()) packageLangCode = "en";
    }
    for (auto* folder : {&PACKAGE_PATH, &OVERLAY_PATH}) {
        const std::string jsonPath = *folder + "lang/" + packageLangCode + ".json";
        auto& translations = (folder == &PACKAGE_PATH) ? rootTranslations : overlayTranslations;
        if (isFile(jsonPath) && parseJsonToMap(jsonPath, translations))
            translations.erase(CAPITAL_ULTRAHAND_PROJECT_NAME);
    }
}

// A package's or overlay's name as listed (read after readListTranslations)
static const std::string& listName(const std::unordered_map<std::string, std::string>& translations, const std::string& name) {
    if (translations.empty()) return name;
    const auto it = translations.find(name);
    return (it != translations.end()) ? it->second : name;
}

[[gnu::noinline]] static void clearPackageTranslations() {
    translatedPackagePath.clear();
    std::unique_lock<std::shared_mutex> writeLock(tsl::gfx::s_translationCacheMutex);
    ult::clearTranslationCache();
}

static void unloadPackageTranslations() {
    if (!translatedPackagePath.empty()) clearPackageTranslations();
}

// Puts the package's lang/<language>.json in the translation cache in place of what's there (no
// file: empty). Nothing is read when that package's is already in. The cache translates all that's
// drawn, so the root package's (PACKAGE_PATH) is in only while its own items are built on the main
// menu (they keep their translated text) and on the pages its items open; never on the main menu
// itself, where the overlays, the packages and Ultrahand's own text stay as they are.
static void loadPackageTranslations(const std::string& packagePath) {
    if (translatedPackagePath == packagePath) return;
    readListTranslations();   // (the language too)
    const bool isRoot = (packagePath == PACKAGE_PATH);
    // The root package without a lang file: nothing to put in (the cache is left as it is, empty
    // outside a package), so building the main menu touches it at no point
    if (isRoot && rootTranslations.empty()) {
        unloadPackageTranslations();
        return;
    }
    translatedPackagePath = packagePath;

    const std::string jsonPath = isRoot ? std::string() : packagePath + "lang/" + packageLangCode + ".json";

    std::unique_lock<std::shared_mutex> writeLock(tsl::gfx::s_translationCacheMutex);
    ult::clearTranslationCache();
    if (isRoot) {
        ult::translationCache = rootTranslations;   // kept: the main menu builds the root's items each time
    } else if (isFile(jsonPath) && ult::loadTranslationsFromJSON(jsonPath)) {
        ult::translationCache.erase(CAPITAL_ULTRAHAND_PROJECT_NAME);   // the logo stays
    }
}

// A page opened from a root package item: the root package's translations
static void loadRootTranslationsFor(const std::string& packagePath) {
    if (packagePath == PACKAGE_PATH) loadPackageTranslations(PACKAGE_PATH);
}
bool toPackages = false;
static bool hideDelete = false;
static bool hideUnsupported = false;

static std::string lastCommandMode;
static bool lastCommandIsHold;
static bool lastFooterHighlight;
static bool lastFooterHighlightDefined; 

static std::unordered_map<std::string, std::string> selectedFooterDict;

static tsl::elm::ListItem* selectedListItem;
static tsl::elm::ListItem* lastSelectedListItem;

static std::atomic<bool> lastRunningInterpreter{false};

// ── Timed result symbol for regular items ───────────────────────────────────
// After a regular item's commands finish (a default or hold item in a package,
// the main menu or a selection list, or a hold item on the System / Tools
// pages), its result symbol is shown for RESULT_SYMBOL_NS and then the item's
// normal footer comes back -- the same footer it shows when the page is
// re-entered. A failure's X is not timed: it stays until the page is left
// (pressing the item again replaces it). Radio-style selection items, toggles
// and option/slot items are not affected.
//
// Lifetime safety: a ListItem lives exactly as long as the Gui whose list owns
// it (nothing in Ultrahand removes list items in place), so `item` is only ever
// dereferenced while `owner` is alive, and each owner (PackageMenu, MainMenu,
// SelectionOverlay, UltrahandSettingsMenu) calls dropResultFooterRestore(this)
// in its destructor -- which runs before the base tsl::Gui destructor frees the
// list and its items. A stale pointer is therefore never kept, even if a new
// page is later allocated at the same address.
struct ResultFooterRestore {
    tsl::elm::ListItem* item = nullptr; // item to restore
    const tsl::Gui* owner = nullptr;    // Gui whose list owns `item`
    std::string footer;                 // the item's normal footer
    std::string shownSymbol;            // symbol set on completion; restore only if still shown
    u64 deadlineTick = 0;               // 0 = armed (commands still running), else restore time
    bool faint = false;                 // the item's normal setValue() faint flag
};
static ResultFooterRestore resultFooterRestore;
static constexpr u64 RESULT_SYMBOL_NS = 3'000'000'000ULL; // how long the result symbol stays (3 s)

// Applies a scheduled restore immediately (if the item still shows the symbol we
// set) and clears the state. Armed-but-not-scheduled state is just cleared.
// Safe from any Gui: while state is held, its owner is alive, so its item is too.
[[gnu::noinline]]
static void flushResultFooterRestore() {
    auto& r = resultFooterRestore;
    if (r.item && r.deadlineTick && r.item->getValue() == r.shownSymbol)
        r.item->setValue(r.footer, r.faint);
    r = {};
}

// Regular item click: remember its normal footer before commands start. An
// earlier item still showing its symbol gets its footer back right away.
[[gnu::noinline]]
static void armResultFooterRestore(tsl::elm::ListItem* item, const std::string& footer, bool faint) {
    flushResultFooterRestore();
    auto& r = resultFooterRestore;
    r.item   = item;
    r.owner  = tsl::Overlay::get()->getCurrentGui().get(); // the page the click came from
    r.footer = footer;
    r.faint  = faint;
}

// A success on the armed item: its symbol shows for RESULT_SYMBOL_NS, then its footer.
[[gnu::noinline]]
static void scheduleResultFooterRestore(const tsl::elm::ListItem* item, const std::string& symbol) {
    auto& r = resultFooterRestore;
    if (r.item != item || r.deadlineTick) return;
    r.shownSymbol  = symbol;
    r.deadlineTick = armGetSystemTick() + armNsToTicks(RESULT_SYMBOL_NS);
}

// Called from each owner's handleInput every frame: restores the footer
// once the symbol has been shown long enough. Only the owning page restores, so
// if you open a sub-page within the second, it happens when you come back.
static inline void serviceResultFooterRestore(const tsl::Gui* gui) {
    const auto& r = resultFooterRestore;
    if (r.deadlineTick && r.owner == gui && armGetSystemTick() >= r.deadlineTick)
        flushResultFooterRestore();
}

// Owner destructor hook: forget the item before the page's list is freed.
static inline void dropResultFooterRestore(const tsl::Gui* gui) {
    if (resultFooterRestore.owner == gui)
        resultFooterRestore = {};
}



template<typename Map, typename Func = std::function<std::string(const std::string&)>, typename... Args>
std::string getValueOrDefault(const Map& data, const std::string& key, const std::string& defaultValue, Func formatFunc = nullptr, Args... args) {
    auto it = data.find(key);
    if (it != data.end()) {
        return formatFunc ? formatFunc(it->second, args...) : it->second;
    }
    return defaultValue;
}


[[gnu::noinline]] inline void clearMemory() {
    selectedFooterDict = {};
    clearIniMutexCache();
    clearHexSumCache();
}


// A track bar's resolved ;value= (resolveMenuValue): it starts there instead of at its saved
// value. trackbar / step_trackbar: a number (decimals rounded), clamped to the bar's range, the
// nearest step. named_step_trackbar (names): a step's name, else its number (0 = the first).
// Anything else (or nothing written): unchanged.
static void applyTrackbarValue(tsl::elm::TrackBarV2* bar, const std::string& text,
                               const std::vector<std::string>* names = nullptr) {
    if (text.empty()) return;
    if (names) {
        if (names->empty()) return;
        const auto found = std::find(names->begin(), names->end(), text);
        if (found != names->end())
            bar->setValueAndIndex(static_cast<s16>(found - names->begin()));
        else if (isValidNumber(text))
            bar->setValueAndIndex(static_cast<s16>(ult::stoi(text)));
        return;
    }
    char* end = nullptr;
    const double v = std::strtod(text.c_str(), &end);
    if (end == text.c_str() || *end != '\0' || !std::isfinite(v)) return;
    bar->setValueAndIndex(static_cast<s16>(std::lround(std::max(-32768.0, std::min(32767.0, v)))));
}

inline bool parseBoolFlag(const std::string& name, std::string_view pattern, bool& out);

// ;icon= / ;show_label= on a track bar (all three modes); nothing set: as before
static void styleTrackbar(tsl::elm::TrackBarV2* bar, const std::string& icon, bool showLabel) {
    if (!icon.empty()) bar->setIcon(icon);
    if (!showLabel) bar->setShowLabel(false);
}

inline bool parseBoolFlag(const std::string& name, std::string_view pattern, bool& out) {
    const size_t len = pattern.size();
    if (name.compare(0, len, pattern) != 0) return false;
    if (name[len] == 't' && name.compare(len, TRUE_STR_LEN, TRUE_STR) == 0) out = true;
    else if (name[len] == 'f' && name.compare(len, FALSE_STR_LEN, FALSE_STR) == 0) out = false;
    return true;
}


inline void updateSelectionUI(tsl::elm::ListItem* listItem, const std::string& selectedValue) {
    if (lastSelectedListItem) lastSelectedListItem->setValue("");
    if (selectedListItem) selectedListItem->setValue(selectedValue);
    listItem->setValue(CHECKMARK_SYMBOL);
    lastSelectedListItem = listItem;
    //tsl::shiftItemFocus(listItem);
    if (lastSelectedListItem) lastSelectedListItem->triggerClickAnimation();
}


/**
 * @brief Handles updates and checks when the interpreter is running.
 *
 * This function processes the progression of download, unzip, and copy operations,
 * updates the user interface accordingly, and handles the thread failure and abort conditions.
 *
 * @param keysDown A bitset representing keys that are pressed down.
 * @param keysHeld A bitset representing keys that are held down.
 * @return `true` if the operation needs to abort, `false` otherwise.
 */
bool handleRunningInterpreter(uint64_t& keysDown, uint64_t& keysHeld) {
    static int lastPct = -1;
    static uint8_t lastOp = 255;
    static bool inProg = true;
    static uint8_t currentOpIndex = 0;  // Track which operation to check first
    
    static bool wasHoldingR = false;

    const bool isHoldingR = keysHeld & KEY_R && !(keysHeld & ~KEY_R & ALL_KEYS_MASK);
    const bool releasedR = wasHoldingR && !(isHoldingR);
    wasHoldingR = isHoldingR;

    // FIX: More robust abort handling
    if ((releasedR && !(keysHeld & ~KEY_R & ALL_KEYS_MASK) && !stillTouching.load(acquire)) || externalAbortCommands.load(acquire)) {
        // Set all abort flags with proper ordering
        abortDownload.store(true, release);
        abortUnzip.store(true, release);
        abortFileOp.store(true, release);
        abortCommand.store(true, release);
        externalAbortCommands.store(false, release);
        // Reset UI state
        commandSuccess.store(false, release);
        lastPct = -1;
        lastOp = 255;
        inProg = true;
        currentOpIndex = 0;  // Reset operation tracking
        
        return true;
    }
    
    // FIX: Check abort flags with acquire ordering
    if (abortDownload.load(acquire) ||
        abortUnzip.load(acquire) || 
        abortFileOp.load(acquire) || 
        abortCommand.load(acquire)) {
        return true;
    }
    
    // Other input handling
    // X hides the overlay while a command is running (moved off B to prevent
    // accidental hides when the user reflexively presses B to "go back").
    if ((keysDown & KEY_X) && !(keysHeld & ~KEY_X & ALL_KEYS_MASK) && !stillTouching.load(acquire)) {
        tsl::Overlay::get()->hide();
        return true;
    }
    // Swallow B during a running command: consume it so it neither hides nor pops the GUI.
    if ((keysDown & KEY_B) && !(keysHeld & ~KEY_B & ALL_KEYS_MASK)) {
        return true;
    }
    
    if (threadFailure.exchange(false, std::memory_order_acq_rel)) {
        commandSuccess.store(false, release);
    }
    
    // FIX: Ultra-optimized progress tracking - single operation check
    static std::atomic<int>* const pcts[] = {&downloadPercentage, &unzipPercentage, &copyPercentage};
    static const std::string* const syms[] = {&DOWNLOAD_SYMBOL, &UNZIP_SYMBOL, &COPY_SYMBOL};
    
    int currentPct = -1;
    uint8_t currentOp = 255;
    
    // If we know operations are sequential, check current index first
    int pct = pcts[currentOpIndex]->load(acquire);
    
    bool displayed100 = false;
    if (pct >= 0 && pct < 100) {
        // Current operation is active
        currentPct = pct;
        currentOp = currentOpIndex;
    } else if (pct == 100) {
        displayPercentage.store(100, release);
        if (lastSelectedListItem)
            lastSelectedListItem->setValue(*syms[currentOpIndex] + " 100%");
        displayed100 = true;

        // Current operation completed, mark and advance
        pcts[currentOpIndex]->store(-1, release);
        currentOpIndex = (currentOpIndex + 1) % 3;
        
        // Check if next operation is already active
        pct = pcts[currentOpIndex]->load(acquire);
        if (pct >= 0 && pct < 100) {
            currentPct = pct;
            currentOp = currentOpIndex;
        }
    } else {
        // Current operation not active, do a quick scan for any active operation
        for (uint8_t i = 0; i < 3; ++i) {
            pct = pcts[i]->load(acquire);
            if (pct >= 0 && pct < 100) {
                currentPct = pct;
                currentOp = i;
                currentOpIndex = i;
                break;
            }
        }
    }
    
    // Update UI only when necessary
    if (currentOp != 255 && (currentPct != lastPct || currentOp != lastOp)) {
        if (!displayed100) {
            displayPercentage.store(currentPct, release);
            if (lastSelectedListItem)
                lastSelectedListItem->setValue(*syms[currentOp] + " " + ult::to_string(currentPct) + "%");
        }
        lastPct = currentPct;
        lastOp = currentOp;
        inProg = true;  // Reset inProg when we have active operations
    } else if (currentOp == 255 && inProg) {  // Remove lastPct < 0 condition
        displayPercentage.store(-1, release);
        if (lastSelectedListItem && nextToggleState.empty())
            lastSelectedListItem->setValue(INPROGRESS_SYMBOL);
        inProg = false;
        lastPct = -1;  // Reset lastPct for next cycle
    }
    
    return false;
}




static u64 holdStartTick = 0;
static u64 holdDurationMs = 0;
static std::string lastSelectedListItemFooter;
static std::vector<std::vector<std::string>> storedCommands;

// Set clickSound to false for holds that play their own sound when they complete
// (toggles and Exit Overlay System).
bool processHold(uint64_t keysDown, uint64_t keysHeld, u64& holdStartTick, bool& isHolding,
                std::function<void()> onComplete,
                std::function<void()> onRelease = nullptr,
                bool resetStoredCommands = false, bool clickSound = true) {
    if (!lastSelectedListItem) {
        isHolding = false;
        return false;
    }
    
    // Check if user is touch holding or button holding
    const bool isTouchHolding = lastSelectedListItem->isTouchHolding();
    const bool isButtonHolding = (keysHeld & KEY_A);

    // If a touch-initiated hold has turned into a scroll gesture — i.e. the finger
    // slid far enough that the overlay flipped into TouchScroll input mode — treat
    // it exactly as if the finger had lifted and disengage the hold. This is what
    // makes hold-to-execute rows behave like ordinary list items: the moment you
    // move up/down/left/right the touch is handed off to list scrolling instead of
    // the row staying locked in place and charging the progress bar to completion.
    // Note we cannot rely on ListItem::onTouch to notice this, because while a hold
    // is charging runningInterpreter is true, which gates off onTouch dispatch in
    // the overlay's touch loop — so the item never receives the Scroll event. The
    // input-mode check here is the only signal that survives that gate. Button
    // holds (KEY_A) are unaffected since controller input never enters TouchScroll.
    const bool touchScrolledAway = isTouchHolding &&
        tsl::elm::Element::getInputMode() == tsl::InputMode::TouchScroll;

    if ((!isTouchHolding && !isButtonHolding) || touchScrolledAway) {
        // Key/touch released (or the touch became a scroll) — reset everything.
        // Skip the exit rumble/sound when we're just handing off to scrolling so
        // it feels like a plain list scroll rather than a cancelled action.
        setHoldRumble(0, isTouchHolding);
        if (!touchScrolledAway) triggerExitFeedback();
        isHolding = false;
        displayPercentage.store(0, std::memory_order_release);
        runningInterpreter.store(false, std::memory_order_release);
        
        if (resultFooterRestore.item && !resultFooterRestore.deadlineTick)
            resultFooterRestore = {}; // hold cancelled before its commands ran

        if (lastSelectedListItem) {
            // Reset touch hold state
            lastSelectedListItem->resetTouchHold();
            
            if (resetStoredCommands) {
                const bool highlightParam = lastFooterHighlightDefined ? !lastFooterHighlight :
                    !(lastCommandMode == SLOT_STR || lastCommandMode == OPTION_STR) || lastCommandMode.empty();

                lastSelectedListItem->setValue(lastSelectedListItemFooter, highlightParam);
                lastSelectedListItemFooter.clear();
            } else {
                lastSelectedListItem->setValue("", true);
            }
            lastSelectedListItem = nullptr;
            lastFooterHighlight = lastFooterHighlightDefined = false;
        }
        
        if (resetStoredCommands) {
            storedCommands.clear();
            lastCommandMode.clear();
            lastCommandIsHold = false;
            lastKeyName.clear();
        }

        if (onRelease) onRelease();
        return true;
    }
    
    // Directional feedback (only for button input)
    if (keysDown & KEY_UP) lastSelectedListItem->shakeHighlight(tsl::FocusDirection::Up);
    else if (keysDown & KEY_DOWN) lastSelectedListItem->shakeHighlight(tsl::FocusDirection::Down);
    else if (keysDown & KEY_LEFT) lastSelectedListItem->shakeHighlight(tsl::FocusDirection::Left);
    else if (keysDown & KEY_RIGHT) lastSelectedListItem->shakeHighlight(tsl::FocusDirection::Right);
    
    // Update hold progress
    const u64 elapsedMs = armTicksToNs(armGetSystemTick() - holdStartTick) / 1000000;
    const int percentage = std::min(100, static_cast<int>((elapsedMs * 100) / holdDurationMs));
    displayPercentage.store(percentage, std::memory_order_release);
    
    // Hold rumble, ramping with the progress (refreshed every frame while holding)
    if (percentage < 100)
        setHoldRumble(static_cast<u8>(percentage + 1), isTouchHolding);
    
    // Completed hold
    if (percentage >= 100) {
        // A completed touch hold counts as released until the finger lifts
        if (isTouchHolding)
            swallowTouchUntilRelease.store(true, std::memory_order_release);

        setHoldRumble(0, isTouchHolding);
        if (clickSound)
            triggerEnterFeedback();
        else
            triggerRumbleClickFeedback();

        isHolding = false;
        displayPercentage.store(-1, std::memory_order_release);
        
        if (lastSelectedListItem) {
            lastSelectedListItem->resetTouchHold();
            lastSelectedListItem->enableClickAnimation();
            lastSelectedListItem->triggerClickAnimation();
            lastSelectedListItem->disableClickAnimation();
        }
        
        if (onComplete) onComplete();
        return true;
    }
    
    return true; // Continue holding
}


static std::string returnJumpItemName;
static std::string returnJumpItemValue;

// ── Shared helpers ────────────────────────────────────────────────────────────
// These free functions consolidate repeated logic that appears identically in
// multiple handleInput overrides. Extracting them produces a single copy in
// the binary instead of one per class, which LTO cannot merge on its own
// because each class has its own `this` layout.

// Wraps the common setIniFileValue call for the Ultrahand config section.
// Called 17× in this file; centralising removes repeated argument setup at
// each call site.
[[gnu::noinline]]
static void setUltrahandConfig(const std::string& key, const std::string& value) {
    setIniFileValue(ULTRAHAND_CONFIG_INI_PATH, ULTRAHAND_PROJECT_NAME, key, value);

    // Grace period: overlays built with libultrahand before 2.6.0 only read haptic_feedback,
    // so Button Haptics keeps it in step for them
    if (key == "button_haptics")
        setIniFileValue(ULTRAHAND_CONFIG_INI_PATH, ULTRAHAND_PROJECT_NAME, "haptic_feedback", value);
}

// Handles the wallpaper-reload side-effect block that follows interpreter
// completion in PackageMenu and MainMenu.
[[gnu::noinline]]
static void handleWallpaperReload() {
    closeInterpreterThread();
    ult::reloadWallpaper();
    if (useSoundEffects) {
        reloadSoundCacheNow.store(true, std::memory_order_release);
        signalSound();
    }
}

// Handles the goBackAfter flag that appears identically in 6 handleInput
// overrides. Returns true when the flag was set (caller should propagate).
[[gnu::noinline]]
static bool handleGoBackAfter() {
    if (goBackAfter.exchange(false, std::memory_order_acq_rel)) {
        suppressNextBackFeedback.store(true, std::memory_order_release);
        simulatedBack.store(true, std::memory_order_release);
        return true;
    }
    return false;
}

// Settings > Home Shortcut, on the main settings page: + alone (or a tap on the header logo) exits
// Ultrahand and clicks HOME when released, and held as long as a HOME long press (kHomeLongHold)
// it exits and holds HOME (quick settings). The virtual controller is attached first: if it can't
// be (no controller slot free), Ultrahand stays open and warns. The press is made in
// exitServices(), once the overlay is off the screen. Another button, or the finger leaving the
// logo, cancels it. logoTap: the logo was tapped (released on it) since the last frame. True while
// + / the logo is in use.
static HomePad homePad;                             // attached, pressed on exit
static u64 homeOnExitNs = 0;                        // HOME hold to press on exit (0: none)
[[gnu::noinline]] static bool homeShortcut(u64 keysDown, u64 keysHeld, bool logoTap) {
    static u64 s_downNs = 0;                        // held since (0: not)
    static bool s_logo = false;                     // held on the logo, not +
    static bool s_wasOnLogo = false;
    const bool plusAlone = (keysHeld & KEY_PLUS) && !(keysHeld & ~KEY_PLUS & ALL_KEYS_MASK);
    const bool onLogo = touchingMenu.load(std::memory_order_acquire);
    const bool logoDown = onLogo && !s_wasOnLogo;   // finger just came onto the logo
    s_wasOnLogo = onLogo;
    if (!s_downNs) {
        if (!logoDown && !((keysDown & KEY_PLUS) && plusAlone && !stillTouching.load(std::memory_order_acquire)))
            return false;
        s_logo = logoDown;
        s_downNs = ult::nowNs();
        return true;
    }

    const bool anyKey = (keysHeld & ALL_KEYS_MASK) != 0;
    u64 holdNs;
    if (s_logo ? (!onLogo || anyKey) : !plusAlone) { // released: a click; else cancelled
        if (s_logo ? !logoTap : anyKey) { s_downNs = 0; return false; }
        holdNs = kHomeShortHold;
    } else if (ult::nowNs() - s_downNs >= kHomeLongHold) {
        holdNs = kHomeLongHold;
    } else {
        return true;                                // still held
    }

    s_downNs = 0;
    if (!attachHomePad(homePad)) {                  // HOME can't be pressed here: stay open
        if (tsl::notification)
            tsl::notification->showNow(NOTIFY_HEADER + NO_CONTROLLER_SLOT, 23);
        return true;
    }
    homeOnExitNs = holdNs;                          // exit as B does on the main menu
    ult::launchingOverlay.store(true, std::memory_order_release);
    exitingUltrahand.store(true, std::memory_order_release);
    tsl::setNextOverlay(OVERLAY_PATH+"ovlmenu.ovl");
    tsl::Overlay::get()->close(true);
    return true;
}

// Commands finished: the clicked item shows ✓ / ✗ and can be clicked again.
[[gnu::noinline]] static void markCommandResult() {
    isDownloadCommand.store(false, std::memory_order_release);
    if (lastSelectedListItem) {
        const bool success = commandSuccess.load(std::memory_order_acquire);
        lastSelectedListItem->setValue(success ? CHECKMARK_SYMBOL : CROSSMARK_SYMBOL);
        if (success) scheduleResultFooterRestore(lastSelectedListItem, CHECKMARK_SYMBOL);   // armed items only
        lastSelectedListItem->enableClickAnimation();
        lastSelectedListItem = nullptr;
    }
}

// Commands finished: the double rumble if they failed, the sound cache refreshed, the feedback.
[[gnu::noinline]] static void interpreterDoneFeedback() {
    if (!commandSuccess.load())
        triggerRumbleDoubleClick.store(true, std::memory_order_release);
    if (useSoundEffects)
        reloadSoundCacheNow.store(true, std::memory_order_release);
    signalFeedback();
}

// Handles the full interpreter-completion block shared by PackageMenu and
// MainMenu: updates the list-item footer/checkmark/toggle, closes the thread,
// resets percentages, and triggers sound/rumble feedback.
// packageConfigIniPath is the only value that differs between the two callers.
[[gnu::noinline]]
static void handleInterpreterCompletion(const std::string& packageConfigIniPath, const tsl::Gui* owner) {
    isDownloadCommand.store(false, std::memory_order_release);
    // Single-use: whether the command batch that just finished included an "open" that
    // actually fired (as opposed to failing its own file-exists check). Consumed here
    // unconditionally so it can never leak into a later, unrelated command's completion.
    const bool launchesOverlay = lastCommandLaunchesOverlay.exchange(false, std::memory_order_acq_rel);

    if (lastSelectedListItem) {
        const bool success = commandSuccess.load(std::memory_order_acquire);

        if (lastCommandMode == OPTION_STR || lastCommandMode == SLOT_STR) {
            if (success) {
                if (isFile(packageConfigIniPath)) {
                    auto packageConfigData = getParsedDataFromIniFile(packageConfigIniPath);

                    if (auto it = packageConfigData.find(lastKeyName); it != packageConfigData.end()) {
                        auto& optionSection = it->second;

                        if (auto footerIt = optionSection.find(FOOTER_STR);
                            footerIt != optionSection.end() &&
                            footerIt->second.find(NULL_STR) == std::string::npos)
                        {
                            auto footerHighlightIt = optionSection.find(FOOTER_HIGHLIGHT_STR);
                            if (footerHighlightIt != optionSection.end()) {
                                bool footerHighlightFromIni = (footerHighlightIt->second == TRUE_STR);
                                lastSelectedListItem->setValue(footerIt->second, !footerHighlightFromIni);
                            } else {
                                lastSelectedListItem->setValue(footerIt->second, false);
                            }
                        }
                    }

                    lastCommandMode.clear();
                } else {
                    lastSelectedListItem->setValue(launchesOverlay ? LAUNCH_SYMBOL : CHECKMARK_SYMBOL);
                }
            } else {
                lastSelectedListItem->setValue(CROSSMARK_SYMBOL);
            }
        } else {
            if (nextToggleState.empty()) {
                const std::string& resultSymbol = success ? (launchesOverlay ? LAUNCH_SYMBOL : CHECKMARK_SYMBOL) : CROSSMARK_SYMBOL;
                lastSelectedListItem->setValue(resultSymbol);

                // Regular item: show the result for RESULT_SYMBOL_NS, then its normal footer.
                // A failure (red X) is not timed and stays until the page is left. Overlay
                // launches are skipped too, since the overlay is closing anyway.
                if (success && !launchesOverlay && resultFooterRestore.owner == owner)
                    scheduleResultFooterRestore(lastSelectedListItem, resultSymbol);
            } else {
                const std::string finalState = success
                    ? nextToggleState
                    : (nextToggleState == CAPITAL_ON_STR ? CAPITAL_OFF_STR : CAPITAL_ON_STR);

                lastSelectedListItem->setValue(finalState);
                static_cast<tsl::elm::ToggleListItem*>(lastSelectedListItem)
                    ->setState(finalState == CAPITAL_ON_STR);
                setIniFileValue(packageConfigIniPath, lastKeyName, FOOTER_STR, finalState);

                lastKeyName.clear();
                nextToggleState.clear();
            }
        }

        lastSelectedListItem->enableClickAnimation();
        lastSelectedListItem = nullptr;
        lastFooterHighlight = lastFooterHighlightDefined = false;
    }

    // Anything still only armed did not get scheduled above: forget it.
    if (resultFooterRestore.item && !resultFooterRestore.deadlineTick)
        resultFooterRestore = {};

    closeInterpreterThread();
    resetPercentages();

    interpreterDoneFeedback();
}
// ─────────────────────────────────────────────────────────────────────────────

// Resets both simulated navigation inputs in one atomic step. Called as a
// paired two-liner 8 times across handleInput overrides; a single call site
// produces one copy in the binary instead of sixteen inline instructions.
[[gnu::noinline]]
static void resetSimulatedInputs() {
    simulatedNextPage.exchange(false, std::memory_order_acq_rel);
    simulatedMenu.exchange(false, std::memory_order_acq_rel);
}

// Handles the triggerExit flag: consumes it and transitions cleanly to
// ovlmenu.ovl. Byte-for-byte identical in SettingsMenu, ScriptOverlay,
// SelectionOverlay, and MainMenu. PackageMenu keeps its own inline copy
// because it also drains returnContextStack before closing.
[[gnu::noinline]]
static void handleTriggerExit() {
    if (triggerExit.exchange(false, std::memory_order_acq_rel)) {
        ult::launchingOverlay.store(true, std::memory_order_release);
        tsl::setNextOverlay(OVERLAY_PATH + "ovlmenu.ovl");
        tsl::Overlay::get()->close();
    }
}

// The root package's exit commands run once for each time Ultrahand was shown and then left. Hiding
// isn't leaving it, and neither is a launch combo while it wasn't opened since.
static bool rootExitDue = false;   // (set by Overlay::onShow)

// Left while a notification is showing: Ultrahand hides and closes when that is over. The exit
// commands run now, on the interpreter thread. If it can't start, exitServices() runs them.
[[gnu::noinline]]
static void startRootExitCommands() {
    exitingUltrahand.store(true, std::memory_order_release);
    if (!rootExitDue || !isFile(PACKAGE_PATH + EXIT_PACKAGE_FILENAME)) return;
    auto commands = loadSpecificSectionFromIni(PACKAGE_PATH + EXIT_PACKAGE_FILENAME, "exit");
    if (commands.empty()) return;
    runningInterpreter.store(true, std::memory_order_release);
    if (executeInterpreterCommands(std::move(commands), PACKAGE_PATH, "exit", true))
        rootExitDue = false;
}

// Defined after returnContextStack is declared (~line 4179); forward-declared
// here so ScriptOverlay::handleInput() (which precedes that point) can call it.
static bool handleTriggerReturnToPackages(const std::string& packagePath);

// The interpreter hold-and-launch pattern shared by SelectionOverlay,
// PackageMenu, and MainMenu. The callers differ only in the path string
// passed to executeInterpreterCommands; all other logic is identical.
// Returns true when a hold is in progress so the caller can return early.
[[gnu::noinline]]
static bool handleCommandHold(uint64_t keysDown, uint64_t keysHeld, const std::string& cmdPath) {
    bool isHolding = (lastCommandIsHold && runningInterpreter.load(std::memory_order_acquire));
    if (!isHolding) return false;
    const bool isToggleHold = (lastCommandMode == TOGGLE_STR);
    processHold(keysDown, keysHeld, holdStartTick, isHolding, [&cmdPath, isToggleHold]() {
        displayPercentage.store(-1, std::memory_order_release);
        lastCommandIsHold = false;
        lastSelectedListItem->setValue(INPROGRESS_SYMBOL);
        if (isToggleHold)
            nextToggleState == CAPITAL_ON_STR ? triggerOnFeedback() : triggerOffFeedback();
        executeInterpreterCommands(std::move(storedCommands), cmdPath, lastKeyName);
        lastRunningInterpreter.store(true, std::memory_order_release);
    }, isToggleHold ? []() { nextToggleState.clear(); } : std::function<void()>(nullptr), true, !isToggleHold);
    return true;
}

// Shared tail of both the overlay-list and package-list STAR_KEY handlers.
// Writes the wasInHiddenMode flag, triggers a page refresh, and fires the
// move-feedback rumble/sound.  Extracted from two separate lambda bodies;
// the compiler cannot merge those on its own because they are distinct types.
[[gnu::noinline]]
static void finishStarAction() {
    wasInHiddenMode = inHiddenMode.load(std::memory_order_acquire);
    if (wasInHiddenMode) {
        inMainMenu.store(false, std::memory_order_release);
        reloadMenu2 = true;
    }
    refreshPage.store(true, std::memory_order_release);
    triggerMoveFeedback();
}

// Common preamble of the SETTINGS_KEY handler in both the overlay-list and
// package-list click listeners.  Clears the menu-mode flags (lastMenu,
// inMainMenu/inHiddenMode) and clears the pending jump item strings.
[[gnu::noinline]]
static void prepareSettingsNavigation() {
    if (!inHiddenMode.load(std::memory_order_acquire)) {
        lastMenu.clear();
        inMainMenu.store(false, std::memory_order_release);
    } else {
        lastMenu = "hiddenMenuMode";
        inHiddenMode.store(false, std::memory_order_release);
    }
    jumpItemName.clear();
    jumpItemValue.clear();
}

// Records a jump-return target for the main-menu SYSTEM_SETTINGS_KEY handler.
// This identical 3-line block appears four times inside different lambda
// operator() bodies in drawCommandsMenu, so it must be a free function to
// get a single binary copy.
[[gnu::noinline]]
static void setSystemSettingsReturn(const std::string& jumpName) {
    skipJumpReset.store(false, std::memory_order_release);
    returnJumpItemName = jumpName;
    returnJumpItemValue.clear();
}
// Toggle for Button Haptics and Touch Haptics.
// The setting is flipped before the click feedback fires, so turning haptics on gives a rumble
// and turning them off doesn't. The other haptics setting still applies as usual.
class HapticsToggleListItem : public tsl::elm::ToggleListItem {
public:
    HapticsToggleListItem(const std::string& text, bool& setting, bool touch)
        : ToggleListItem(text, setting, ON, OFF, true), m_setting(setting), m_touch(touch) {}

    bool onClick(u64 keys) override {
        if ((keys & KEY_A) && !(keys & ~KEY_A & ALL_KEYS_MASK) && !runningInterpreter.load(std::memory_order_acquire)) {
            m_setting = !m_setting;

            // Turning Touch Haptics on: let the release click rumble
            if (m_touch && m_setting)
                touchReleaseClickTick.store(0, std::memory_order_release);
        }
        return ToggleListItem::onClick(keys);
    }

    bool onTouch(tsl::elm::TouchEvent event, s32 currX, s32 currY, s32 prevX, s32 prevY, s32 initialX, s32 initialY) override {
        // Turning Touch Haptics off: skip the rumble when the item lights up
        if (m_touch && m_setting && event == tsl::elm::TouchEvent::Hold && m_touched && !m_touchShown)
            touchReleaseClickTick.store(armGetSystemTick(), std::memory_order_release);
        return ToggleListItem::onTouch(event, currX, currY, prevX, prevY, initialX, initialY);
    }

private:
    bool& m_setting;
    const bool m_touch;  // true for Touch Haptics, false for Button Haptics
};

// Forward declaration of the MainMenu class.
class MainMenu;

class UltrahandSettingsMenu : public tsl::Gui {
private:
    std::string entryName, entryMode, overlayName, dropdownSelection, settingsIniPath;
    bool isInSection = false, inQuotes = false, isFromMainMenu = false;
    std::string languagesVersion = APP_VERSION;
    //int MAX_PRIORITY = 20;
    std::string comboLabel;

    static inline bool exitOnBack = false;  // static so it survives the System / Tools page swap
    bool softwareHasUpdated = false;

    bool rightAlignmentState;

    u64 holdStartTick;
    bool isHolding = false;
    bool exitItemFocused = false;

    // Actions for the hold-to-execute items on the System and Tools pages
    enum HoldAction : u8 {
        kHoldExitOverlaySystem,
        kHoldRestoreDefaults,
        kHoldRestoreRootPkg,
        kHoldCleanInis,
        kHoldDotClean,
        kHoldNtpSync
    };
    u8 m_holdAction = kHoldExitOverlaySystem;

    // Adds a hold-to-execute item that runs `action` once the hold completes
    [[gnu::noinline]]
    void addHoldItem(tsl::elm::List* list, const std::string& title, u8 action, bool isMini = true) {
        auto* item = new tsl::elm::ListItem(title, "", isMini);
        item->enableTouchHolding();
        item->setValue(HOLD_A_SYMBOL, true);
        item->setClickListener([this, item, action](uint64_t keys) {
            if ((keys & KEY_A) && !(keys & ~KEY_A & ALL_KEYS_MASK)) {
                if (!isHolding) {
                    isHolding = true;
                    m_holdAction = action;
                    runningInterpreter.store(true, release);
                    lastSelectedListItemFooter = HOLD_A_SYMBOL;   // not a ✓ still showing
                    item->setValue(INPROGRESS_SYMBOL);
                    lastSelectedListItem = item;

                    holdStartTick = armGetSystemTick();
                    displayPercentage.store(1, std::memory_order_release);
                }
                return true;
            }
            return false;
        });
        item->disableClickAnimation();
        list->addItem(item);
    }

    // Restore Defaults: resets all Ultrahand settings along with the theme, wallpaper and sounds,
    // then restarts Ultrahand. The defaults are written again on startup. The [memory] section
    // of config.ini is left alone.
    [[gnu::noinline]]
    static void restoreDefaults() {
        auto ini = getParsedDataFromIniFile(ULTRAHAND_CONFIG_INI_PATH);
        ini[ULTRAHAND_PROJECT_NAME] = {{IN_OVERLAY_STR, TRUE_STR}};  // reopen into the overlay
        saveIniFileData(ULTRAHAND_CONFIG_INI_PATH, ini);

        // Notifications are on by default
        if (!isFile(NOTIFICATIONS_FLAG_FILEPATH)) {
            if (FILE* file = std::fopen(NOTIFICATIONS_FLAG_FILEPATH.c_str(), "w"))
                std::fclose(file);
        }

        // Theme
        deleteFileOrDirectory(THEME_CONFIG_INI_PATH);
        if (isFile(THEMES_PATH + "default.ini"))
            copyFileOrDirectory(THEMES_PATH + "default.ini", THEME_CONFIG_INI_PATH);

        // Wallpaper
        deleteFileOrDirectory(WALLPAPER_PATH);
        deleteFileOrDirectory(wallpaperIniPath());
        ult::anim::clearState();

        // Sounds
        deleteFileOrDirectoryByPattern(LOADED_SOUNDS_PATH + "*.wav");
        if (isFile(SOUNDS_PATH + "default.zip"))
            unzipFile(SOUNDS_PATH + "default.zip", LOADED_SOUNDS_PATH);

        ult::launchingOverlay.store(true, std::memory_order_release);
        tsl::setNextOverlay(OVERLAY_PATH + "ovlmenu.ovl", "--skipCombo --comboReturn");
        tsl::Overlay::get()->close();
    }

    // Clean System INIs: removes overlays.ini and packages.ini entries for overlays and packages
    // that are no longer installed (or aren't ones: a packages folder's "lang"), their keys that are
    // no longer used, and config.ini keys that are no longer used.
    [[gnu::noinline]]
    static void cleanStaleIniEntries() {
        // Old config.ini keys (haptic_feedback stays for now: older overlays still read it, and
        // Button Haptics keeps it up to date, see setUltrahandConfig)
        {
            auto ini = getParsedDataFromIniFile(ULTRAHAND_CONFIG_INI_PATH);
            const auto sectionIt = ini.find(ULTRAHAND_PROJECT_NAME);
            if (sectionIt != ini.end()) {
                IniSection& keys = sectionIt->second;
                size_t removed = 0;
                for (const char* key : {"switch2_style", "page_recall", "launch_recall"})
                    removed += keys.erase(key);
                if (removed)
                    saveIniFileData(ULTRAHAND_CONFIG_INI_PATH, ini);
            }
        }

        // Overlays and packages that are no longer installed. A folder that can't be read is
        // skipped, so nothing gets removed because of a read error.
        for (u32 i = 0; i < 2; ++i) {
            const bool packages = (i == 1);
            const std::string& dir = packages ? PACKAGE_PATH : OVERLAY_PATH;
            if (!isDirectory(dir))
                continue;

            const std::string& iniPath = packages ? PACKAGES_INI_FILEPATH : OVERLAYS_INI_FILEPATH;
            auto ini = getParsedDataFromIniFile(iniPath);
            bool changed = false;
            for (auto it = ini.begin(); it != ini.end();) {
                const std::string path = dir + it->first;
                if (it->first.empty() ||
                    (packages ? (isDirectory(path) && !isNotPackageFolder(it->first.c_str())) : isFile(path))) {
                    // custom_name / custom_version: replaced by the lang folders
                    if (it->second.erase("custom_name") + it->second.erase("custom_version"))
                        changed = true;
                    ++it;
                } else {
                    it = ini.erase(it);
                    changed = true;
                }
            }
            if (changed)
                saveIniFileData(iniPath, ini);
        }
    }

    // Runs when a hold-to-execute item on the System or Tools page completes
    [[gnu::noinline]]
    void runHoldAction() {
        if (m_holdAction == kHoldRestoreDefaults) {
            restoreDefaults();
            return;
        }

        // Dot Clean SD Card and NTP Sync Time run on the interpreter thread like package commands
        if (m_holdAction >= kHoldDotClean) {
            const bool dotClean = (m_holdAction == kHoldDotClean);
            if (lastSelectedListItem) {
                armResultFooterRestore(lastSelectedListItem, HOLD_A_SYMBOL, true);   // ✓, then the hold symbol
                lastSelectedListItem->setValue(INPROGRESS_SYMBOL);
            }
            executeInterpreterCommands({{dotClean ? "dot-clean" : "ntp-sync", dotClean ? "/" : "pool.ntp.org"}}, "", "");
            lastRunningInterpreter.store(true, std::memory_order_release);
            return;
        }

        if (m_holdAction != kHoldExitOverlaySystem) {
            // Restore Root Pkg deletes the root package.ini. The main menu writes the
            // default one again the next time it is opened.
            if (m_holdAction == kHoldRestoreRootPkg)
                deleteFileOrDirectory(PACKAGE_PATH + PACKAGE_FILENAME);
            else
                cleanStaleIniEntries();

            runningInterpreter.store(false, std::memory_order_release);
            displayPercentage.store(0, std::memory_order_release);
            if (lastSelectedListItem) {
                armResultFooterRestore(lastSelectedListItem, HOLD_A_SYMBOL, true);   // ✓, then the hold symbol
                lastSelectedListItem->setValue(CHECKMARK_SYMBOL);
                scheduleResultFooterRestore(lastSelectedListItem, CHECKMARK_SYMBOL);
                lastSelectedListItem = nullptr;
            }
            lastSelectedListItemFooter.clear();
            return;
        }
        triggerExitFeedback();
        if (requestOverlayExit()) {
            ult::launchingOverlay.store(true, std::memory_order_release);
            tsl::Overlay::get()->close();
        }
    }

    // UI settings' Sounds and Wallpaper rows: the value in the off text colour while off (the dots),
    // and Wallpaper's under the frosted glass too. Decided as it's drawn: Frosted Glass can be
    // switched on its own page while this one waits below, and nothing rebuilds it on the way back.
    // Only a change sets the colour.
    class OffValueListItem : public tsl::elm::ListItem {
    public:
        OffValueListItem(const std::string& title, bool offUnderGlass)
            : tsl::elm::ListItem(title), m_offUnderGlass(offUnderGlass) {}
        void draw(tsl::gfx::Renderer* renderer) override {
            const bool off = (m_offUnderGlass && useFrostedGlass) || this->getValue() == OPTION_SYMBOL;
            if (off != m_off || !m_set) {
                m_off = off;
                m_set = true;
                if (off) this->setValueColor(tsl::offTextColor);
                else     this->clearValueColor();
            }
            tsl::elm::ListItem::draw(renderer);
        }
    private:
        bool m_offUnderGlass, m_off = false, m_set = false;
    };

    tsl::elm::ListItem* addListItem(tsl::elm::List* list, const std::string& title, const std::string& value, const char* targetMenuStr) {
        const bool wallpaper = !strcmp(targetMenuStr, "wallpaperMenu");
        auto* listItem = (wallpaper || !strcmp(targetMenuStr, "soundsMenu")) ? new OffValueListItem(title, wallpaper)
                                                                            : new tsl::elm::ListItem(title);
        listItem->setValue(value);
        listItem->setClickListener([listItem, targetMenu = std::string(targetMenuStr)](uint64_t keys) {
            if (runningInterpreter.load(acquire))
                return false;

            if ((keys & KEY_A && !(keys & ~KEY_A & ALL_KEYS_MASK))) {

                if (targetMenu == "softwareUpdateMenu") {
                    deleteFileOrDirectory(SETTINGS_PATH+"RELEASE.ini");
                    downloadFile(LATEST_RELEASE_INFO_URL, SETTINGS_PATH, false, true);
                } else if (targetMenu == "themeMenu") {
                    if (!isFile(THEMES_PATH+"classic.ini")) {
                        downloadFile(INCLUDED_THEME_FOLDER_URL+"classic.ini", THEMES_PATH, false, true);
                    }
                    if (!isFile(THEMES_PATH+"ultra.ini")) {
                        downloadFile(INCLUDED_THEME_FOLDER_URL+"ultra.ini", THEMES_PATH, false, true);
                    }
                }

                //tsl::shiftItemFocus(listItem);
                tsl::changeTo<UltrahandSettingsMenu>(targetMenu);
                selectedListItem = listItem;
                return true;
            }
            return false;
        });
        list->addItem(listItem);
        return listItem;
    }
    
    template<typename Container>
    void handleSelection(tsl::elm::List* list, const Container& items, const std::string& defaultItem, const std::string& iniKey, const std::string& targetMenu) {
        
        const bool isComboMenu = (targetMenu == KEY_COMBO_STR);
        // Reset so a selection left over from a previous page is never the one cleared
        lastSelectedListItem = nullptr;
        std::string mappedItem;
        for (const auto& item : items) {
            mappedItem = item;
            if (isComboMenu)
                convertComboToUnicode(mappedItem);
    
            tsl::elm::ListItem* listItem = new tsl::elm::ListItem(mappedItem);
            listItem->setRadioSelector();
            if (item == defaultItem) {
                listItem->setValue(CHECKMARK_SYMBOL);
                lastSelectedListItem = listItem;
            }
            listItem->setClickListener([item, mappedItem, iniKey, isComboMenu, listItem](uint64_t keys) {
                if (runningInterpreter.load(acquire))
                    return false;
                

                if ((keys & KEY_A && !(keys & ~KEY_A & ALL_KEYS_MASK))) {
                    setUltrahandConfig(iniKey, item);
                    
                    if (isComboMenu) {
                        // Also set it in tesla config
                        setIniFileValue(TESLA_CONFIG_INI_PATH, TESLA_STR, iniKey, item);
                        // Combo is now set explicitly, so the first menu combo press must not overwrite it
                        updateMenuCombos = false;

                        // Remove this key combo from any overlays using it (both key_combo and mode_combos)
                        removeKeyComboFromOthers(item, "");
                            
                        // Reload the overlay key combos to reflect changes
                        tsl::hlp::loadEntryKeyCombos();
                    }
                    
                    reloadMenu = true;
                    
                    updateSelectionUI(listItem, mappedItem);
                    
                    return true;
                }
                return false;
            });
            list->addItem(listItem);
        }
    }

    
    void addUpdateButton(tsl::elm::List* list, const std::string& title, const std::string& versionLabel) {
        auto* listItem = new tsl::elm::ListItem(title);
        listItem->setValue(versionLabel, true);
        if (isVersionGreaterOrEqual(versionLabel.c_str(), APP_VERSION) && versionLabel != APP_VERSION)
            listItem->setValueColor(tsl::onTextColor);
    
        listItem->setClickListener([this, listItem](uint64_t keys) {
            static bool executingCommands = false;
            if (runningInterpreter.load(acquire)) {
                return false;
            } else {
                if (executingCommands && commandSuccess.load(acquire)) {
                    softwareHasUpdated = true;
                    triggerMenuReload = true;

                    // Handle nx-ovlloader reloading if necessary
                #if defined(__SWITCH2__)
                    // (kaiHEN's plugin: getLoaderVersion() is the running one, read once; the
                    // header of /kaihen/plugins/nx-ovlloader/nx-ovlloader.nso, read again, the one now on
                    // the SD card)
                    const std::string versionBefore = getLoaderVersion();
                    const std::string versionAfter  = cleanVersionLabel(ult::module::version("nx-ovlloader", "nx-ovlloader"));
                #else
                    const std::string versionBefore = cleanVersionLabel(loaderInfo);
                    const std::string versionAfter  = cleanVersionLabel(extractVersionFromBinary("/atmosphere/contents/420000000007E51A/exefs.nsp"));
                #endif
                    if (!versionAfter.empty() && versionAfter != versionBefore) {
                        if (requestOverlayReload()) {
                            relaunchUltrahand();
                            return true;
                        }
                    }
                }
                executingCommands = false;
            }
        
            if (!(keys & KEY_A && !(keys & ~KEY_A & ALL_KEYS_MASK)))
                return false;
            
            executingCommands = true;
            isDownloadCommand.store(true, release);
        
            const bool disableLoaderUpdate = isFile(FLAGS_PATH + "NO_LOADER_UPDATES.flag");
            //const bool disableMasterVolumePatchUpdate = isFile(FLAGS_PATH + "NO_MASTER_VOLUME_PATCH.flag");
            //const bool masterVolumePatchAlreadyExists = isDirectory("/atmosphere/exefs_patches/audio_mastervolume/");
            const std::string latestVersion = cleanVersionLabel(parseValueFromIniSection(SETTINGS_PATH + "RELEASE.ini", "Release Info", "latest_version"));
            const std::string dlSounds = DOWNLOADS_PATH + "sounds/";
        #if defined(__SWITCH2__)
            // nx-ovlloader is kaiHEN's nx-ovlloader plugin (its folder holds the .nso and its flags).
            const std::string dlLoader = DOWNLOADS_PATH + "nx-ovlloader/";
            constexpr const char* atmLoader = "/kaihen/plugins/nx-ovlloader/";
        #else
            const std::string dlLoader = DOWNLOADS_PATH + "420000000007E51A/";
            constexpr const char* atmLoader = "/atmosphere/contents/420000000007E51A/";
        #endif
            //const std::string dlMasterVol = DOWNLOADS_PATH + "audio_mastervolume/";
            //constexpr const char* atmMasterVol = "/atmosphere/exefs_patches/audio_mastervolume/";
        
            std::vector<std::vector<std::string>> cmds = {{"try:"}};
        
            auto addBackup = [&]() {
                cmds.push_back({"delete", dlSounds});
                cmds.push_back({"cp", LOADED_SOUNDS_PATH, dlSounds});
                if (disableLoaderUpdate) {
                    cmds.push_back({"delete", dlLoader});
                    cmds.push_back({"cp", atmLoader, dlLoader});
                }
                //if (disableMasterVolumePatchUpdate && masterVolumePatchAlreadyExists) {
                //    cmds.push_back({"delete", dlMasterVol});
                //    cmds.push_back({"cp", atmMasterVol, dlMasterVol});
                //}
            };
        
            auto addRestore = [&]() {
                cmds.push_back({"mv", dlSounds, LOADED_SOUNDS_PATH});
                if (disableLoaderUpdate)
                    cmds.push_back({"mv", dlLoader, atmLoader});
                if (!latestVersion.empty())
                    cmds.push_back({"set-json-val", HB_APPSTORE_JSON, "version", latestVersion});

                //if (disableMasterVolumePatchUpdate) {
                //    if (masterVolumePatchAlreadyExists) {
                //        // Restore original patch exactly
                //        cmds.push_back({"delete", atmMasterVol});
                //        cmds.push_back({"mv", dlMasterVol, atmMasterVol});
                //    } else {
                //        // Patch did NOT exist originally → ensure update didn't add it
                //        cmds.push_back({"delete", atmMasterVol});
                //    }
                //}
            };
        
            // Try #1: update.ini (Switch 2: update-ounce.ini)
            const std::string updateIni = DOWNLOADS_PATH + UPDATER_INI_NAME;
            cmds.push_back({"delete", updateIni});
            cmds.push_back({"download-no-retry", LATEST_UPDATER_INI_URL, DOWNLOADS_PATH});
            addBackup();
            cmds.push_back({"exec", "update", updateIni});
            cmds.push_back({"delete", updateIni});
            addRestore();
        
            // Try #2: sdout.zip (Switch 2: sdout-ounce.zip)
            const std::string sdoutZip = DOWNLOADS_PATH + UPDATER_SDOUT_NAME;
            cmds.push_back({"try:"});
            cmds.push_back({"delete", sdoutZip});
            cmds.push_back({"download", LATEST_SDOUT_ZIP_URL, DOWNLOADS_PATH});
            addBackup();
            cmds.push_back({"unzip", sdoutZip, ROOT_PATH});
            cmds.push_back({"delete", sdoutZip});
            addRestore();
        
            runningInterpreter.store(true, release);
            executeInterpreterCommands(std::move(cmds), "", "");
            listItem->disableClickAnimation();
            listItem->setValue(INPROGRESS_SYMBOL);
            lastSelectedListItem = listItem;
            //tsl::shiftItemFocus(listItem);
            lastRunningInterpreter.store(true, std::memory_order_release);
            if (lastSelectedListItem)
                lastSelectedListItem->triggerClickAnimation();
            return true;
        });
        list->addItem(listItem);
    }

    // Creates a toggle bound to `state` and the INI key `iniKeyStr`. The key is always a
    // literal, so taking const char* builds the std::string here instead of at every caller.
    // Theme settings: Dynamic Logo's toggle while that page is up (shown locked under Uniform Logo). Set
    // when the row is made, cleared when the page is built again.
    static inline tsl::elm::ToggleListItem* s_dynamicLogoItem = nullptr;
    // Menu settings: Root Package First's toggle while that page is up (shown locked under Inline Packages)
    static inline tsl::elm::ToggleListItem* s_rootPackageFirstItem = nullptr;
    // Notification settings: Compact Size's toggle while that page is up (shown locked without Switch 2 Style)
    static inline tsl::elm::ToggleListItem* s_compactSizeItem = nullptr;

    void createToggleListItem(tsl::elm::List* list, const std::string& title, bool& state, const char* iniKeyStr,
                              const bool invertLogic = false, const bool useReloadMenu = false, const bool useReloadMenu2 = false, const bool isMini = true) {

        const bool isTouchHaptics = !strcmp(iniKeyStr, "touch_haptics");
        const bool isHaptics = isTouchHaptics || !strcmp(iniKeyStr, "button_haptics");
        auto* toggleListItem = isHaptics
            ? new HapticsToggleListItem(title, state, isTouchHaptics)
            : new tsl::elm::ToggleListItem(title, invertLogic ? !state : state, ON, OFF, isMini);
        // Shown locked (the locked circle colour) while another setting overrides them; they still
        // switch, and keep their own value: Dynamic Logo under Uniform Logo, Root Package First
        // under Inline Packages (nothing to order then), Compact Size without Switch 2 Style
        if (!strcmp(iniKeyStr, "dynamic_logo")) {
            s_dynamicLogoItem = toggleListItem;
            toggleListItem->setLockedLook(useUniformLogo);
        } else if (!strcmp(iniKeyStr, "root_package_first")) {
            s_rootPackageFirstItem = toggleListItem;
            toggleListItem->setLockedLook(useInlinePackages);
        } else if (!strcmp(iniKeyStr, "notifications_compact_size")) {
            s_compactSizeItem = toggleListItem;
            toggleListItem->setLockedLook(!useSwitch2Notifications);
        }
        toggleListItem->setStateChangedListener([&state, iniKey = std::string(iniKeyStr), invertLogic, useReloadMenu, useReloadMenu2, listItem = toggleListItem, firstState = std::optional<bool>()](bool newState) mutable {
            tsl::Overlay::get()->getCurrentGui()->requestFocus(listItem, tsl::FocusDirection::None);
            
            // Calculate the actual logical state first
            const bool actualState = invertLogic ? !newState : newState;
            
        #ifdef ULTRAHAND_OUNCE_BACKEND
            if (iniKey == "ounce_chat_hold_ms")   // Hold C to Open: saved as its time
                setUltrahandConfig(iniKey, std::to_string(uhBackendSetChatHold(actualState)));
            else
        #endif
            setUltrahandConfig(iniKey, actualState ? TRUE_STR : FALSE_STR);

            // Store actualState on first click
            if (!firstState.has_value()) {
                firstState = actualState;
            }

            if (iniKey == "page_swap") {
                triggerMenuReload = firstState.value() != state;
            } else if (iniKey == "right_alignment") {
                if (!state) tsl::gfx::Renderer::moveLayerTo(1280-32 - tsl::gfx::getUnderscanPixels().first, 1280-448);
                else        tsl::gfx::Renderer::moveLayerTo(0, 0);
            } else if (iniKey == "notifications") {
                if (!state) {
                    if (!ult::isFile(NOTIFICATIONS_FLAG_FILEPATH)) {
                        FILE* file = std::fopen((NOTIFICATIONS_FLAG_FILEPATH).c_str(), "w");
                        if (file) {
                            std::fclose(file);
                        }
                    }
                } else {
                    deleteFileOrDirectory(NOTIFICATIONS_FLAG_FILEPATH);
                }
            } else if (iniKey == "sound_effects") {
                if (actualState) {
                    Audio::initialize();
                } else {
                    Audio::exit();
                }
            } else if (iniKey == "inline_packages") {
                if (s_rootPackageFirstItem) s_rootPackageFirstItem->setLockedLook(actualState);
            } else if (iniKey == "uniform_logo") {
                if (s_dynamicLogoItem) s_dynamicLogoItem->setLockedLook(actualState);
            } else if (iniKey == "notifications_switch_2_style") {
                if (s_compactSizeItem) s_compactSizeItem->setLockedLook(!actualState);
            } else if (iniKey == "clean_version_labels") {
                returnJumpItemValue = cleanVersionLabel(returnJumpItemValue);
            } else if (iniKey == "hide_overlay_versions" || iniKey == "hide_package_versions") {
                returnJumpItemValue.clear();
            } else if (iniKey == "auto_ntp_sync") {
                if (!state) {
                    if (!ult::isFile(NTP_SYNC_PENDING_FLAG_FILEPATH)) {
                        FILE* file = std::fopen((NTP_SYNC_PENDING_FLAG_FILEPATH).c_str(), "w");
                        if (file) {
                            std::fclose(file);
                        }
                    }
                }
            }

            state = actualState;  // the haptics toggles have already set it

            // Switched on: drop the old glass frames (the wallpaper stays up until the glass has
            // drawn). Switched off: reload the wallpaper so it shows right away. While the wallpaper
            // stands in for the glass (a held game, ult::glassFallback), or is about to (switched on
            // in one, glass::heldNow), it's already up and stays: reloading it would restart an
            // animated one on every switch.
            if (iniKey == "frosted_glass") {
                if (useFrostedGlass) ult::glass::dropFrames();
                if (!ult::glassFallback.load(std::memory_order_acquire) &&
                    !(useFrostedGlass && !ult::limitedMemory && !ult::wallpaperData.empty() && ult::glass::heldNow()))
                    reloadWallpaper();
            }
            
            if (useReloadMenu) reloadMenu = true;
            if (useReloadMenu2) reloadMenu2 = true;
        });
        list->addItem(toggleListItem);
    }

#ifdef ULTRAHAND_OUNCE_BACKEND
    static inline bool useHoldCToOpen = true;   // Hold C to Open (config.ini ounce_chat_hold_ms)
#endif

    // Settings toggles as a table: addToggleRows walks the rows in order and calls
    // createToggleListItem for each, so the call is compiled once instead of per toggle.
    enum ToggleFlags : u8 { kInvert = 1, kReloadMenu = 2, kReloadMenu2 = 4, kNoIniRead = 8 };
    struct ToggleRow {
        const std::string* title;
        bool* state;
        const char* iniKey;
        bool defaultValue;   // when the key is missing from config.ini
        u8 flags;            // ToggleFlags; kNoIniRead: state is already loaded, keep it
    };
    using IniSection = std::map<std::string, std::string>;
    static bool iniBool(const IniSection& section, const char* key, bool defaultValue) {
        const auto it = section.find(key);
        return (it != section.end()) ? (it->second == TRUE_STR) : defaultValue;
    }
    template <size_t N>
    void addToggleRows(tsl::elm::List* list, const IniSection* section, const ToggleRow (&rows)[N]) {
        addToggleRows(list, section, rows, N);
    }
    void addToggleRows(tsl::elm::List* list, const IniSection* section, const ToggleRow* rows, size_t count) {
        for (size_t i = 0; i < count; ++i) {
            const ToggleRow& r = rows[i];
            if (!(r.flags & kNoIniRead)) *r.state = iniBool(*section, r.iniKey, r.defaultValue);
            createToggleListItem(list, *r.title, *r.state, r.iniKey,
                                 r.flags & kInvert, r.flags & kReloadMenu, r.flags & kReloadMenu2);
        }
    }

    std::vector<std::string> filesList;

    // Theme has two pages: the theme list (left) and its settings (right). The pages swap in
    // place (tsl::swapTo, same stack depth), so B from either page returns to the settings
    // menu, and the reload flags (reloadMenu / reloadMenu2 / themeWasChanged) set on one page
    // still apply when leaving.
    // Wallpaper works the same way: the wallpaper list (left) and the selected wallpaper's
    // settings (right), only while a wallpaper is selected.
    static const char* pagePartner(const std::string& sel, bool* isLeft) {
        if (sel == "themeMenu")             { *isLeft = true;  return "themeSettingsMenu"; }
        if (sel == "systemMenu")            { *isLeft = true;  return "toolsMenu"; }
        if (sel == "toolsMenu")             { *isLeft = false; return "systemMenu"; }
        if (sel == "themeSettingsMenu")     { *isLeft = false; return "themeMenu"; }
        if (sel == "wallpaperMenu")         { *isLeft = true;  return hasWallpaperSettings() ? "wallpaperSettingsMenu" : nullptr; }
        if (sel == "wallpaperSettingsMenu") { *isLeft = false; return "wallpaperMenu"; }
        return nullptr;
    }
    static inline std::string s_wallpaperName;     // selected wallpaper's file ("" = none), for its settings page
    // config.ini current_wallpaper is a file name in the wallpapers folder; older configs
    // hold the name alone.
    static bool isWallpaperFileName(const std::string& s) {
        for (const char* ext : { ".rgba", ".png", ".uaw" }) {
            const size_t n = strlen(ext);
            if (s.size() > n && s.compare(s.size() - n, n, ext) == 0) return true;
        }
        return false;
    }
    // Wallpaper list state: the filter (0 All, 1 Videos, 2 Images; config.ini wallpaper_filter,
    // read once per run), each item's file name ("" = none), and the file the next build should
    // put the cursor on if it is listed (set by Y and by the page switch).
    static inline u8 s_wallFilter = 0xFF;
    static inline std::string s_wallJumpFile;
    static inline bool s_wallJumpSet = false;
    std::vector<std::pair<tsl::elm::Element*, std::string>> m_wallItems;
    std::string m_wallJumpText, m_wallJumpValue;   // the list's cursor item (exact text + value)
    std::string m_langCheckedLabel;                // language menu: name of the checked language
    static u8 wallpaperFilter() {
        if (s_wallFilter > 2) {
            const std::string v = parseValueFromIniSection(ULTRAHAND_CONFIG_INI_PATH, ULTRAHAND_PROJECT_NAME, "wallpaper_filter");
            s_wallFilter = (v == "videos") ? 1 : (v == "images") ? 2 : 0;
        }
        return s_wallFilter;
    }
    // On the wallpaper pages frosted glass is set aside while a wallpaper is selected, so the
    // wallpaper and its Light / Color changes are visible (with "none" the glass stays). Only
    // ult::useFrostedGlass is changed, config.ini is left alone. The wallpaper is loaded when
    // the glass is set aside and freed again on return (reloadWallpaper). Glass and wallpaper
    // share one block of memory, so on return the overlay holds the last wallpaper frame until
    // the glass has a fresh one (see ult::glassStartPauseUntilNs). With reload false the caller
    // loads the wallpaper.
    static inline bool s_glassSetAside = false;
    static void setGlassAside(bool aside, bool reload = true) {
        if (aside == s_glassSetAside || (aside && (!useFrostedGlass || ult::limitedMemory))) return;   // (4 MB: no glass)
        s_glassSetAside = aside;
        useFrostedGlass = !aside;
        if (useFrostedGlass) ult::glass::refreshFrames();
        if (reload) reloadWallpaper();
    }
    // A on a theme list item (the default item and every theme file share this). The default
    // theme: themes/default.ini if it exists, else the built-in one.
    static bool selectTheme(uint64_t keys, const std::string& themeName, const std::string& themeFile, tsl::elm::ListItem* listItem) {
        if (runningInterpreter.load(acquire)) return false;
        if (!(keys & KEY_A && !(keys & ~KEY_A & ALL_KEYS_MASK))) return false;
        const bool isDefault = themeName == DEFAULT_STR;
        setUltrahandConfig("current_theme", themeName);
        if (isDefault) deleteFileOrDirectory(THEME_CONFIG_INI_PATH);
        const bool copy = !isDefault || isFile(themeFile);
        if (copy) {
            copyFileOrDirectory(themeFile, THEME_CONFIG_INI_PATH);
            copyPercentage.store(-1, release);
        }
        if (!isDefault || !copy) tsl::initializeTheme();
        tsl::initializeThemeVars();
        reloadMenu = reloadMenu2 = true;
        updateSelectionUI(listItem, isDefault ? DEFAULT : themeName);
        themeWasChanged = true;
        return true;
    }
    // The focused wallpaper item's file becomes the cursor of the list's next build.
    void rememberWallpaperCursor() {
        const tsl::elm::Element* const focused = this->getFocusedElement();
        for (const auto& it : m_wallItems)
            if (it.first == focused) { s_wallJumpFile = it.second; s_wallJumpSet = true; return; }
    }
    // The adjustments page exists only while a wallpaper is selected. From 6 MB up, full colour
    // and 4-bit colour keep separate values (see ult::wallpaperAdjustSection).
    static bool hasWallpaperSettings() { return !s_wallpaperName.empty() && !ult::limitedMemory; }

    // wallpaper.ini helpers (see ult::wallpaperIniPath)
    static void setAnimatedWallpaper(const std::string& path) {
        if (!path.empty() || !parseValueFromIniSection(wallpaperIniPath(), "wallpaper", "animated").empty())
            setIniFileValue(wallpaperIniPath(), "wallpaper", "animated", path);
    }
    // The adjustment page's trackbars (owned by that page; owner guards the swap order) and
    // the value each last saved to wallpaper.ini, shared by the slider callbacks and Y (reset).
    static inline tsl::elm::TrackBarV2* s_wallBars[ult::WA_COUNT] = {};
    static inline const void* s_wallBarsOwner = nullptr;
    static inline s16 s_wallSaved[ult::WA_COUNT] = {};
    // Transparency (the wallpaper's own alpha, ult::wallpaperAlpha): its trackbar shows
    // 15 - alpha, so further right = more see-through; saved as wallpaper.ini "alpha".
    static inline tsl::elm::TrackBarV2* s_wallAlphaBar = nullptr;
    static inline s8 s_wallAlphaSaved = -1;
    // Frosted Glass trackbars and their defaults (used by the menu and the Y reset).
    // The glass uses Red, Green and Blue only while Use Background Color is off; otherwise it
    // takes the theme's background color (ult::glassRed / Green / Blue at 0xFF).
    struct GlassBar { const std::string* label; u8* value; const char* key; s16 lo, hi, def; };
    static inline bool s_glassUseBackgroundColor = true;   // glass_use_background_color
    static inline u8 s_glassColor[3] = {0, 0, 0};          // glass_red, glass_green, glass_blue
    static inline const GlassBar kGlassBars[5] = {
        { &BLUR,     &ult::glassBlurRadius, "glass_blur_radius", 1, 7,  1 },
        { &DARKNESS, &ult::glassDarkness,   "glass_darkness",    0, 12, ult::kGlassDarknessDefault },
        { &RED,      &s_glassColor[0],      "glass_red",         0, 15, 0 },
        { &GREEN,    &s_glassColor[1],      "glass_green",       0, 15, 0 },
        { &BLUE,     &s_glassColor[2],      "glass_blue",        0, 15, 0 },
    };
    tsl::elm::TrackBarV2* m_glassBars[5] = {};
    tsl::elm::List* m_glassList = nullptr;

    // Sets a glass trackbar's value; a color channel only reaches the glass while
    // Use Background Color is off
    static void setGlassValue(u32 i, u8 v) {
        *kGlassBars[i].value = v;
        if (i < 2) {
            ult::glass::noteSettingEdit();  // blur and darkness need a fresh capture
        } else if (!s_glassUseBackgroundColor) {
            u8* const live[3] = {&ult::glassRed, &ult::glassGreen, &ult::glassBlue};
            *live[i - 2] = v;
        }
    }

    void addGlassBar(u32 i) {
        const GlassBar& g = kGlassBars[i];
        auto* bar = new tsl::elm::TrackBarV2(*g.label, "", g.lo, g.hi, "", nullptr, nullptr, {}, "",
                                             false, false, -1, false, true);
        bar->setValueAndIndex(*g.value);
        bar->setSimpleCallback([bar, i](s16 value, s16) {
            const GlassBar& g = kGlassBars[i];
            const u8 v = static_cast<u8>(std::clamp<s16>(value, g.lo, g.hi));
            if (v != *g.value)
                setGlassValue(i, v);
            if (bar->isFinalUpdate()) {
                if (i < 2)
                    ult::glass::noteSettingEdit();
                setUltrahandConfig(g.key, ult::to_string(v));
            }
        });
        m_glassBars[i] = bar;
        m_glassList->addItem(bar);
    }

    // Red, Green and Blue are only listed while Use Background Color is off. They are the
    // last items on the page, so they are added back at the end.
    void showGlassColorBars(bool show) {
        for (u32 i = 2; i < 5; ++i) {
            if (show && !m_glassBars[i]) {
                addGlassBar(i);
            } else if (!show && m_glassBars[i]) {
                m_glassList->removeItem(m_glassBars[i]);
                m_glassBars[i] = nullptr;
            }
        }
    }
    static void saveWallpaperAlpha(s8 alpha) {
        if (alpha == s_wallAlphaSaved) return;
        setIniFileValue(wallpaperIniPath(), ult::wallpaperAdjustSection(s_wallpaperName), "alpha", ult::to_string(alpha));
        s_wallAlphaSaved = alpha;
    }
    static void saveWallpaperAdjust(u32 i, s16 value) {
        if (value == s_wallSaved[i]) return;
        setIniFileValue(wallpaperIniPath(), ult::wallpaperAdjustSection(s_wallpaperName), ult::kWallpaperAdjustKeys[i], ult::to_string(value));
        s_wallSaved[i] = value;
    }

    // Loads the adjustments and the alpha from wallpaper.ini [<file> - full], or
    // [<file> - limited] in 4-bit colour. Everything is 0 for "" or a missing section.
    static void loadWallpaperAdjust(const std::string& name) {
        std::map<std::string, std::map<std::string, std::string>> ini;
        if (!name.empty()) ini = getParsedDataFromIniFile(wallpaperIniPath());
        const auto sec = ini.find(name.empty() ? name : ult::wallpaperAdjustSection(name));
        for (u32 i = 0; i < ult::WA_COUNT; ++i) {
            int v = 0;
            if (sec != ini.end()) {
                const auto it = sec->second.find(ult::kWallpaperAdjustKeys[i]);
                if (it != sec->second.end() && !it->second.empty()) v = ult::stoi(it->second);
            }
            ult::wallpaperAdjust[i].store(static_cast<s8>(std::max(-100, std::min(v, 100))), std::memory_order_relaxed);
        }
        int a = -1;                                   // "" = no wallpaper: the theme's alpha
        if (!name.empty()) {
            a = ult::kDefaultWallpaperAlpha;
            if (sec != ini.end()) {
                const auto it = sec->second.find("alpha");
                if (it != sec->second.end() && !it->second.empty()) a = std::max(0, std::min(ult::stoi(it->second), 15));
            }
        }
        ult::wallpaperAlpha.store(static_cast<s8>(a), std::memory_order_relaxed);
    }
    // The wallpaper page's footer offers "Presets" only while a wallpaper is selected.
    void updateWallpaperFooter() {
        if (auto* frame = static_cast<tsl::elm::OverlayFrame*>(this->getTopElement()))
            frame->m_pageRightName = hasWallpaperSettings() ? PRESETS : std::string();
    }
    // Page cursors {left, right}, like pkgPageCursors: saved when switching pages,
    // cleared when B leaves the pages.
    static inline std::pair<std::string, std::string> s_themePageCursors;
    static inline std::pair<float, float> s_themePageOffsets{-1.0f, -1.0f};   // their scroll positions
    static inline std::pair<size_t, size_t> s_themePageIndices{SIZE_MAX, SIZE_MAX};   // and the items' places (a name can be there twice)

public:
    // Scroll memory: one place per settings page
    size_t pageKey() const override { return pageKeyOf(dropdownSelection); }
    bool logoActive() const override { return useHomeShortcut && dropdownSelection.empty(); }   // Home Shortcut, main page only

    UltrahandSettingsMenu(const std::string& selection = {}) : dropdownSelection(selection) {
        lastSelectedListItemFooter.clear();
    }

    ~UltrahandSettingsMenu() {
        dropResultFooterRestore(this); // before the base Gui destructor frees this page's items
        lastSelectedListItemFooter.clear();
        if (s_wallBarsOwner == this) {             // its trackbars die with this page
            for (auto& b : s_wallBars) b = nullptr;
            s_wallAlphaBar = nullptr;
            s_wallBarsOwner = nullptr;
            ult::endWallpaperAdjustEdit();         // end the live preview and bake the values in
        }
        if (dropdownSelection == "softwareUpdateMenu") {
            devImageData.clear();
            devImageData.shrink_to_fit();
            devImageDismissTick = 0;
            devImageDismissing  = false;
        }
    }

    virtual tsl::elm::Element* createUI() override {
        inSettingsMenu = dropdownSelection.empty();
        inSubSettingsMenu = !dropdownSelection.empty();
        
        auto* list = new tsl::elm::List();
        
        if (dropdownSelection.empty()) {
            addHeader(list, MAIN_SETTINGS);
            
            // Load INI once and extract all values
            auto ultrahandIniData = getParsedDataFromIniFile(ULTRAHAND_CONFIG_INI_PATH);
            auto sectionIt = ultrahandIniData.find(ULTRAHAND_PROJECT_NAME);
            
            // Extract all values with defaults
            std::string defaultLang;
            std::string keyCombo;
            std::string currentTheme;
            std::string currentSounds;
            std::string currentWallpaper;
            
            if (sectionIt != ultrahandIniData.end()) {
                auto langIt = sectionIt->second.find(DEFAULT_LANG_STR);
                if (langIt != sectionIt->second.end()) {
                    defaultLang = langIt->second;
                }
                
                auto comboIt = sectionIt->second.find(KEY_COMBO_STR);
                if (comboIt != sectionIt->second.end()) {
                    keyCombo = comboIt->second;
                }
                
                auto themeIt = sectionIt->second.find("current_theme");
                if (themeIt != sectionIt->second.end()) {
                    currentTheme = themeIt->second;
                }
                
                auto soundsIt = sectionIt->second.find("current_sounds");
                if (soundsIt != sectionIt->second.end()) {
                    currentSounds = soundsIt->second;
                }

                if (!limitedMemory) {
                    auto wallpaperIt = sectionIt->second.find("current_wallpaper");
                    if (wallpaperIt != sectionIt->second.end()) {
                        currentWallpaper = wallpaperIt->second;
                    }
                    auto glassIt = sectionIt->second.find("frosted_glass");
                    useFrostedGlass = (glassIt != sectionIt->second.end()) && (glassIt->second == TRUE_STR);
                }
            }
            
            // Apply defaults and processing
            trim(keyCombo);
            defaultLang = defaultLang.empty() ? "en" : defaultLang;
            keyCombo = keyCombo.empty() ? defaultCombos[0] : keyCombo;
            convertComboToUnicode(keyCombo);
            currentTheme = (currentTheme.empty() || currentTheme == DEFAULT_STR) ? DEFAULT : currentTheme;

            if (currentSounds.empty())
                currentSounds = isDirectory(LOADED_SOUNDS_PATH) ? DEFAULT : OPTION_SYMBOL;
            else if (currentSounds == DEFAULT_STR)
                currentSounds = DEFAULT;   // shown in the UI language, as the theme's

            if (!limitedMemory) {
                currentWallpaper = (currentWallpaper.empty() || currentWallpaper == OPTION_SYMBOL) ? OPTION_SYMBOL : currentWallpaper;
                if (isWallpaperFileName(currentWallpaper)) dropExtension(currentWallpaper);   // shown without it
            }
            
            addListItem(list, KEY_COMBO, keyCombo, KEY_COMBO_STR.c_str());
            addListItem(list, LANGUAGE, defaultLang, "languageMenu");
            addListItem(list, NOTIFICATIONS, DROPDOWN_SYMBOL, "notificationsMenu");
            addListItem(list, SYSTEM, DROPDOWN_SYMBOL, "systemMenu");
            addListItem(list, SOFTWARE_UPDATE, DROPDOWN_SYMBOL, "softwareUpdateMenu");

            addHeader(list, UI_SETTINGS);
            addListItem(list, THEME, currentTheme, "themeMenu");
            addListItem(list, SOUNDS, currentSounds, "soundsMenu");

            if (!limitedMemory) {   // not on 4 MB heaps: no wallpaper, and glass never runs there
                addListItem(list, WALLPAPER, currentWallpaper, "wallpaperMenu");   // (its value colour: see OffValueListItem)
                addListItem(list, FROSTED_GLASS, DROPDOWN_SYMBOL, "glassMenu");
            }
            addListItem(list, WIDGET, DROPDOWN_SYMBOL, "widgetMenu");

            //addGap(list, 12);
            addListItem(list, MISCELLANEOUS, DROPDOWN_SYMBOL, "miscMenu");

        } else if (dropdownSelection == KEY_COMBO_STR) {
            addHeader(list, KEY_COMBO);
            std::string defaultCombo = parseValueFromIniSection(ULTRAHAND_CONFIG_INI_PATH, ULTRAHAND_PROJECT_NAME, KEY_COMBO_STR);
            trim(defaultCombo);
            // Fresh install (no key_combo stored yet): mark the default combo, since it is the one in use
            if (defaultCombo.empty()) defaultCombo = defaultCombos[0];
            handleSelection(list, defaultCombos, defaultCombo, KEY_COMBO_STR, KEY_COMBO_STR);
        } else if (dropdownSelection == "languageMenu") {
            // Language names and their codes (lang/<code>.json), in menu order.
            static const std::string* const defaultLanguagesRepresentation[14] = {
                &ENGLISH, &SPANISH, &FRENCH, &GERMAN, &JAPANESE, &KOREAN, &ITALIAN,
                &DUTCH, &PORTUGUESE, &RUSSIAN, &UKRAINIAN, &POLISH,
                &SIMPLIFIED_CHINESE, &TRADITIONAL_CHINESE
            };
            static constexpr const char* defaultLanguages[14] = {"en", "es", "fr", "de", "ja", "ko", "it", "nl", "pt", "ru", "uk", "pl", "zh-cn", "zh-tw"};
            addHeader(list, LANGUAGE);
            const std::string defaulLang = parseValueFromIniSection(ULTRAHAND_CONFIG_INI_PATH, ULTRAHAND_PROJECT_NAME, DEFAULT_LANG_STR);
            size_t index = 0;
            std::string langFile;

            for (const char* const langCode : defaultLanguages) {
                const std::string defaultLangMode = langCode;
                langFile = LANG_PATH + defaultLangMode + ".json";
                const bool haveLangFile = isFile(langFile);   // (once: the click listener needs it too)
                if (defaultLangMode != "en" && !haveLangFile)  {index++; continue;}

                tsl::elm::ListItem* listItem = new tsl::elm::ListItem(*defaultLanguagesRepresentation[index]);
                listItem->setRadioLabelSelector();

                listItem->setValue(defaultLangMode);
                if (defaultLangMode == defaulLang) {
                    lastSelectedListItemFooter = defaultLangMode;
                    listItem->setValue(defaultLangMode+" "+CHECKMARK_SYMBOL);
                    lastSelectedListItem = listItem;
                    m_langCheckedLabel = *defaultLanguagesRepresentation[index];
                }
                listItem->setClickListener([skipLang = !haveLangFile, defaultLangMode, langFile, listItem,
                                            label = defaultLanguagesRepresentation[index]](uint64_t keys) {
                    if (runningInterpreter.load(acquire)) return false;

                    static bool hasNotTriggeredAnimation = false;

                    if (hasNotTriggeredAnimation) { // needed because of swapTo
                        listItem->triggerClickAnimation();
                        hasNotTriggeredAnimation = false;
                    }
                    static bool triggerClick = false;

                    if ((keys & KEY_A && !(keys & ~KEY_A & ALL_KEYS_MASK))) {
                        triggerClick = true;
                    }
                    if (triggerClick && tsl::elm::s_currentScrollVelocity <= 1.0f && tsl::elm::s_currentScrollVelocity >= -1.0f) {
                        triggerClick = false;
                        setUltrahandConfig(DEFAULT_LANG_STR, defaultLangMode);
                        unloadPackageTranslations();   // a package's: read again in the new language
                        packageLangCode.clear();
                        rootTranslations.clear();
                        overlayTranslations.clear();
                        listTranslationsRead = false;
                        reloadMenu = reloadMenu2 = true;
                        parseLanguage(langFile);
                        if (skipLang && defaultLangMode == "en") reinitializeLangVars();
                        // Keep the scroll position across the swapTo below (keyed on the item's
                        // name in the new language, which the rebuilt list jumps to)
                        tsl::elm::setJumpOffsetHint(*label, tsl::elm::s_lastListOffset);
                        if (lastSelectedListItem)
                            lastSelectedListItem->setValue(lastSelectedListItemFooter);
                        if (selectedListItem)
                            selectedListItem->setValue(defaultLangMode);
                        listItem->setValue(defaultLangMode + " " + CHECKMARK_SYMBOL);

                        lastSelectedListItem = listItem;
                        //tsl::shiftItemFocus(listItem);
                        lastSelectedListItemFooter = defaultLangMode;
                        languageWasChanged.store(true, release);
                        hasNotTriggeredAnimation = true;

                        tsl::swapTo<UltrahandSettingsMenu>("languageMenu");

                        return true;
                    }
                    return false;
                });
                list->addItem(listItem);
                index++;
            }
        } else if (dropdownSelection == "softwareUpdateMenu") {
            const std::string fullVersionLabel = cleanVersionLabel(parseValueFromIniSection((SETTINGS_PATH+"RELEASE.ini"), "Release Info", "latest_version"));

            if (isVersionGreaterOrEqual(fullVersionLabel.c_str(), APP_VERSION) && fullVersionLabel != APP_VERSION && tsl::notification) {
                tsl::notification->showNow(NOTIFY_HEADER + NEW_UPDATE_IS_AVAILABLE, 23);
            
            }
            
            addHeader(list, SOFTWARE_UPDATE);
            addUpdateButton(list, UPDATE_ULTRAHAND, fullVersionLabel);
            
            PackageHeader overlayHeader;
            overlayHeader.title = "Ultrahand Overlay";
            // e.g. "2.6.0 | nx-ovlloader 2.0.3" (display only)
            overlayHeader.version = std::string(APP_VERSION) + " " + DIVIDER_SYMBOL + " nx-ovlloader " + getLoaderVersion();
            overlayHeader.creator = "ppkantorski";
            overlayHeader.about = ULTRAHAND_ABOUT;
            overlayHeader.credits = ULTRAHAND_CREDITS_START+"WerWolv, HookedBehemoth, B3711, ComplexNarrative, ssky, MasaGratoR, meha,"+ULTRAHAND_CREDITS_END;

            addPackageInfo(list, overlayHeader, OVERLAY_STR);
            overlayHeader.clear();

            if (loadDevImages()) {
                creatorStartTick = nextBlinkTick = blinkEndTick = 0;
                creatorAnimDone = false;
                devImageX = devImageHomeX;

                struct DevImageElement : public tsl::elm::Element {
                    // x range: the table background's left edge (x + 8) to its right edge minus the image width
                    void draw(tsl::gfx::Renderer* r) override {
                        drawDevImage(r, this->getX() + 8, this->getX() + 8 + this->getWidth() - 1 - devImageWidth);
                    }
                    void layout(u16, u16, u16, u16) override {}
                    bool onTouch(tsl::elm::TouchEvent ev, s32 cx, s32 cy,
                                 s32, s32, s32, s32) override {
                        const bool inLandingZone =
                            cx >= static_cast<s32>(devImageX + ult::layerEdge)
                         && cx <  static_cast<s32>(devImageX + devImageWidth + ult::layerEdge)
                         && cy >= 557 && cy < 557 + devImageHeight;

                        // Hold-to-delay: pause slide-in timer while finger rests in landing zone
                        if (ev == tsl::elm::TouchEvent::Touch || ev == tsl::elm::TouchEvent::Hold)
                            devImageTouchHeld = inLandingZone;
                        else if (ev == tsl::elm::TouchEvent::Release)
                            devImageTouchHeld = false;

                        // Tap-to-dismiss: works at any point once the image is at least partially visible
                        constexpr s32 startY = static_cast<s32>(557.0f + devImageHeight);
                        if (ev == tsl::elm::TouchEvent::Touch
                            && devImageDismissTick == 0
                            && devImageCurrentDrawY < startY
                            && cx >= static_cast<s32>(devImageX + ult::layerEdge)
                            && cx <  static_cast<s32>(devImageX + devImageWidth + ult::layerEdge)
                            && cy >= devImageCurrentDrawY
                            && cy <  devImageCurrentDrawY + devImageHeight) {
                            devImageDismissStartY = devImageCurrentDrawY;
                            devImageDismissTick   = armGetSystemTick();
                            devImageDismissing    = true;
                            creatorAnimDone       = true; // ensure draw state machine skips slide-in branch
                        }
                        return false; // non-consuming so scroll still works
                    }
                };
                auto* imgElem = new DevImageElement();
                imgElem->m_isItem  = false;
                imgElem->m_isTable = true;
                list->addItem(imgElem);
            }
        } else if (dropdownSelection == "systemMenu") {
            
            // Version info formatting - stack allocated, optimal size
            char versionString[48];
        #ifdef __SWITCH2__   // the firmware alone: kaiHEN has its own row below (no Atmosphere)
            snprintf(versionString, sizeof(versionString), "HOS %s", hosVersion);
        #else
            snprintf(versionString, sizeof(versionString), "HOS %sAMS %s", 
                     hosVersion, amsVersion);
        #endif
            
            addHeader(list, DEVICE_INFO);
            
            SetSysProductModel model = SetSysProductModel_Invalid;
            setsysGetProductModel(&model);
            
            // Switch is optimal for enum - generates jump table on ARMv8-A
            const char* modelRev;
            switch (model) {
                case SetSysProductModel_Iowa: modelRev = "IowaTegra X1+ (Mariko)"; break;
                case SetSysProductModel_Hoag: modelRev = "HoagTegra X1+ (Mariko)"; break;
                case SetSysProductModel_Calcio: modelRev = "CalcioTegra X1+ (Mariko)"; break;
                case SetSysProductModel_Aula: modelRev = "AulaTegra X1+ (Mariko)"; break;
                case SetSysProductModel_Nx: modelRev = "IcosaTegra X1 (Erista)"; break;
                case SetSysProductModel_Copper: modelRev = "CopperTegra X1 (Erista)"; break;
                default: modelRev = UNAVAILABLE_SELECTION.c_str(); break;
            }
            
            // Pre-allocate and reuse tableData - avoid repeated allocations
            std::vector<std::vector<std::string>> tableData;
            tableData.reserve(7); // Max size needed is 7 rows
            
            // hekate's version as read at start-up (unpackDeviceInfo; "unavailable" if none)
        #ifdef __SWITCH2__   // kaiHEN in hekate's place, with its release (unpackDeviceInfo)
            tableData = {
                {FIRMWARE, versionString},
                {"└ kaiHEN", kaihenVersion[0] ? std::string(kaihenVersion) : UNAVAILABLE_SELECTION},
                {LOCAL_IP, getLocalIpAddress()}
            };
        #else
            tableData = {
                {FIRMWARE, versionString},
                {"└ hekate", hekateVersion},
                {LOCAL_IP, getLocalIpAddress()}
            };
        #endif
            addTable(list, tableData, "", 164, 20, 28, 4);
            
            // Hardware and storage info - clear() is cheap, reuses capacity
            tableData.clear();
        #ifdef __SWITCH2__
            // Switch 2: its development codename (as on Switch 1: Icosa, Iowa, Hoag, Aula) and
            // NVIDIA's custom T239 ("Drake"); the product model above is Switch 1's list.
            // The memory's rate, vendor and model come from its top clock (readSwitch2MemoryInfo):
            // spl:mig's DRAM ID is 0, but each vendor has a single Switch 2 part.
            (void)modelRev;
            readSwitch2MemoryInfo();
            tableData = {
                {HARDWARE, "OunceTegra T239 (Drake)"},
                {MEMORY, memorySize},
                {"└ " + VENDOR, memoryVendor},
                {"└ " + MODEL, memoryModel},
                {STORAGE, usingEmunand ? "emuMMC" : "sysMMC"}
            };
            {   // internal storage: UFS on Switch 2 (eMMC on Switch 1); left out if it can't be read
                const std::string internal = getStorageInfo("emmc");
                if (!internal.empty())
                    tableData.push_back({"└ UFS", internal});
            }
            tableData.push_back({"└ SD Card", getStorageInfo("sdmc")});
        #else
            tableData = {
                {HARDWARE, modelRev},
                {MEMORY, memorySize},
                {"└ " + VENDOR, memoryVendor},
                {"└ " + MODEL, memoryModel},
                {STORAGE, usingEmunand ? "emuMMC" : "sysMMC"},
                {"└ eMMC ", getStorageInfo("emmc")},
                {"└ SD Card", getStorageInfo("sdmc")}
            };
        #endif
            addTable(list, tableData, "", 164, 20, 28, 4);
            
        #ifndef __SWITCH2__   // no speedo / IDDQ (fuse) reading on Switch 2 yet
            // CPU, GPU, and SOC info
            tableData.clear();
            tableData = {{"", "CPU      GPU      SOC"}};
            addTable(list, tableData, "", 163, 9, 2, 0, DEFAULT_STR, "section", "section", RIGHT_STR, true);
            
            tableData.clear();
            
            // Branchless validation check - single bitwise OR instead of 6 comparisons
            if ((cpuSpeedo0 | cpuSpeedo2 | socSpeedo0 | cpuIDDQ | gpuIDDQ | socIDDQ) != 0) {
                tableData = {
                    {"Speedo", customAlign(cpuSpeedo0) + " "+DIVIDER_SYMBOL+" " + customAlign(cpuSpeedo2) + " "+DIVIDER_SYMBOL+" " + customAlign(socSpeedo0)},
                    {"IDDQ",   customAlign(cpuIDDQ) + " "+DIVIDER_SYMBOL+" " + customAlign(gpuIDDQ) + " "+DIVIDER_SYMBOL+" " + customAlign(socIDDQ)}
                };
            } else {
                tableData = {
                    {"Speedo", "⋯    "+DIVIDER_SYMBOL+"    ⋯    "+DIVIDER_SYMBOL+"    ⋯  "},
                    {"IDDQ",   "⋯    "+DIVIDER_SYMBOL+"    ⋯    "+DIVIDER_SYMBOL+"    ⋯  "}
                };
            }
            addTable(list, tableData, "", 164, 20, 1, 4);
        #endif

            //addGap(list, 3);
            
            tableData.clear();

            // Get system memory info
            u64 RAM_Used_system_u = 0, RAM_Total_system_u = 0;
        #ifndef __SWITCH2__
            svcGetSystemInfo(&RAM_Used_system_u, 1, INVALID_HANDLE, 2);
            svcGetSystemInfo(&RAM_Total_system_u, 0, INVALID_HANDLE, 2);
        #else
            // svcGetSystemInfo is not allowed for a Switch 2 plugin. The kernel reports this
            // process's total memory as what it uses plus what is still free in its resource
            // limit, which is the System limit shared by the system services: so total less
            // used is the system memory still free, near what Switch 1 reads from the pool.
            {
                u64 total = 0, used = 0;
                if (R_SUCCEEDED(svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0)) &&
                    R_SUCCEEDED(svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0)) &&
                    total > used) {
                    RAM_Total_system_u = total;
                    RAM_Used_system_u  = used;
                }
            }
        #endif
            
            char ramString[24];
            const float freeRamMB = static_cast<float>(RAM_Total_system_u - RAM_Used_system_u) / (1024.0f * 1024.0f);
            snprintf(ramString, sizeof(ramString), "%.2f MB %s", freeRamMB, FREE.c_str());
            
            [[maybe_unused]] const char* ramColor = freeRamMB >= 9.0f ? "healthy_ram" : (freeRamMB >= 5.0f ? "neutral_ram" : "bad_ram");
            
            auto* systemMemoryHeader = new tsl::elm::CategoryHeader(SYSTEM_RAM);
        #ifdef __SWITCH2__
            if (!RAM_Total_system_u)   // no reading: say so rather than "0.00 MB free"
                systemMemoryHeader->setValue(UNAVAILABLE_SELECTION, tsl::infoTextColor);
            else
        #endif
            systemMemoryHeader->setValue(ramString, getRawColor(ramColor, tsl::infoTextColor));
            list->addItem(systemMemoryHeader);
            
        #ifdef __SWITCH2__
            // Switch 2: the slider sets nx-ovlloader's whole heap (heap_size.bin), which the
            // loader (2 MB), this overlay's file (~2 MB) and the 1080p display buffers
            // (~16.6 MB) share; Ultrahand gets the rest. The bottom is 32 MB: below it
            // Ultrahand has 8 MB or less, no full colour and too little for 1080p wallpapers
            // (nx-ovlloader ignores a smaller heap_size.bin and stays at its 48 MB). The top is
            // 64 MB (the default is 48), for overlays that need it: the heap comes out of the system pool, and
            // only sizes that leave it 16 MB free are listed. On exit the
            // loader resizes its heap (no restart) and reopens the menu.
            {
                // The loader's heap starts at the heap region and ends with the overlay's own heap.
                u64 heapRegion = 0;
                u64 loaderHeap = 0;
                if (envHasHeapOverride() &&
                    R_SUCCEEDED(svcGetInfo(&heapRegion, InfoType_HeapRegionAddress, CUR_PROCESS_HANDLE, 0))) {
                    const u64 end = reinterpret_cast<u64>(envGetHeapOverrideAddr()) + envGetHeapOverrideSize();
                    if (end > heapRegion) loaderHeap = end - heapRegion;
                }
                const u32 currentMB = static_cast<u32>((loaderHeap + (512u << 10)) >> 20);

                if (!currentMB) {
                    auto* loaderItem = new tsl::elm::ListItem(OVERLAY_MEMORY);
                    loaderItem->setValue(UNAVAILABLE_SELECTION);
                    list->addItem(loaderItem);
                } else {
                    std::vector<u32> sizesMB = {32, 40, 48, 56, 64};
                    // Only sizes that leave the system 16 MB (nx-ovlloader keeps as much free).
                    constexpr float SAFETY_MARGIN_MB = 16.0f;
                    if (RAM_Total_system_u != 0)
                        sizesMB.erase(std::remove_if(sizesMB.begin(), sizesMB.end(), [&](u32 mb) {
                            return mb > currentMB &&
                                   static_cast<float>(mb - currentMB) > freeRamMB - SAFETY_MARGIN_MB;
                        }), sizesMB.end());
                    // The size in use is always listed (the loader steps down if the system refused one).
                    if (std::find(sizesMB.begin(), sizesMB.end(), currentMB) == sizesMB.end())
                        sizesMB.insert(std::upper_bound(sizesMB.begin(), sizesMB.end(), currentMB), currentMB);

                    std::vector<std::string> labels;
                    labels.reserve(sizesMB.size());
                    for (const u32 mb : sizesMB)
                        labels.push_back(std::to_string(mb) + " MB");

                    auto* heapTrackbar = new tsl::elm::NamedStepTrackBarV2(
                        OVERLAY_MEMORY, "", labels,
                        nullptr, nullptr, {}, "",
                        false, false
                    );
                    u8 initialStep = 0;
                    for (u8 i = 0; i < sizesMB.size(); ++i)
                        if (sizesMB[i] == currentMB) { initialStep = i; break; }

                    auto lastSliderMB = std::make_shared<u32>(currentMB);
                    const bool haveFreeRam = RAM_Total_system_u != 0;
                    heapTrackbar->setSimpleCallback([this, systemMemoryHeader, freeRamMB, haveFreeRam,
                                                     lastSliderMB, sizesMB, currentMB](s16 value, s16 index) {
                        if (index < 0 || static_cast<size_t>(index) >= sizesMB.size()) return;
                        const u32 newMB = sizesMB[index];
                        const u32 previousMB = *lastSliderMB;
                        if (newMB == previousMB) return;
                        *lastSliderMB = newMB;

                        // The free figure as it will be with the new heap, as on Switch 1.
                        const float freeAfterHeapMB = freeRamMB + static_cast<float>(currentMB) - static_cast<float>(newMB);
                        const auto updateRamDisplay = [&]() {
                            if (!haveFreeRam) return;
                            char buf[24];
                            snprintf(buf, sizeof(buf), "%.2f MB %s", freeAfterHeapMB, FREE.c_str());
                            const char* color = freeAfterHeapMB >= 9.0f ? "healthy_ram" : (freeAfterHeapMB >= 5.0f ? "neutral_ram" : "bad_ram");
                            systemMemoryHeader->setValue(buf, getRawColor(color, tsl::infoTextColor));
                        };

                        // Refuse growing into the last 16 MB the system has free.
                        if (haveFreeRam && newMB > currentMB &&
                            static_cast<float>(newMB - currentMB) > freeRamMB - SAFETY_MARGIN_MB) {
                            updateRamDisplay();
                            if (tsl::notification)
                                tsl::notification->showNow(NOTIFY_HEADER + NOT_ENOUGH_MEMORY, 23);
                            this->exitOnBack = false;
                            return;
                        }

                        setOverlayHeapSize(static_cast<OverlayHeapSize>(mbToBytes(newMB)));
                        this->exitOnBack = (newMB != currentMB);
                        updateRamDisplay();
                        // Below 32 MB Ultrahand has 8 MB or less after the display buffers:
                        // no full colour (and below 28 MB, no wallpaper). One notice each time
                        // the slider crosses 32 MB, down or back up.
                        constexpr u32 fullQualityMB = 32;
                        if (tsl::notification) {
                            if (previousMB >= fullQualityMB && newMB < fullQualityMB)
                                tsl::notification->showNow(NOTIFY_HEADER + IMAGE_QUALITY_DEGRADED, 23);
                            else if (previousMB < fullQualityMB && newMB >= fullQualityMB)
                                tsl::notification->showNow(NOTIFY_HEADER + IMAGE_QUALITY_RESTORED, 23);
                        }
                    });
                    heapTrackbar->setProgress(initialStep);
                    heapTrackbar->disableClickAnimation();
                    list->addItem(heapTrackbar);
                }
            }
        #else
            // Overlay Memory options: 4 / 6 / 8 / 10 MB always, plus the custom size
            // ([memory] custom_overlay_memory_MB, 12 MB and up) and the size in use if it is
            // 12 MB or more and differs from the custom one (set by another tool). Ascending.
            const std::string customMemoryStr = parseValueFromIniSection(ULTRAHAND_CONFIG_INI_PATH, MEMORY_STR, "custom_overlay_memory_MB");
            
            u32 customMemoryMB = 0;
            
            if (!customMemoryStr.empty()) {
                bool isValid = true;
                for (char c : customMemoryStr) {
                    if (c < '0' || c > '9') { isValid = false; break; }
                }
                if (isValid) {
                    const int parsedValue = std::atoi(customMemoryStr.c_str());
                    if (parsedValue >= 12 && parsedValue % 2 == 0) {
                        customMemoryMB = static_cast<u32>(parsedValue);
                        heapSizeCache.customSizeMB = customMemoryMB;
                    }
                }
            }
            
            const u32 currentHeapMB = bytesToMB(static_cast<u64>(currentHeapSize));
            
            std::vector<u32> heapSizesMB = {4, 6, 8, 10};
            if (customMemoryMB) heapSizesMB.push_back(customMemoryMB);
            if (currentHeapMB >= 12 && currentHeapMB != customMemoryMB) heapSizesMB.push_back(currentHeapMB);
            // 4-10 are already in order and both extra sizes are 12 MB or more (and never equal),
            // so the only thing that can be out of order is the last pair.
            if (heapSizesMB.size() == 6 && heapSizesMB[5] < heapSizesMB[4])
                std::swap(heapSizesMB[4], heapSizesMB[5]);

            std::vector<std::string> heapSizeLabels;
            heapSizeLabels.reserve(heapSizesMB.size());
            for (const u32 mb : heapSizesMB)
                heapSizeLabels.push_back(std::to_string(mb) + " MB");
            
            auto* heapTrackbar = new tsl::elm::NamedStepTrackBarV2(
                OVERLAY_MEMORY, "", heapSizeLabels,
                nullptr, nullptr, {}, "",
                false, false
            );
            
            u8 initialStep = 1;   // 6 MB fallback; the size in use is always listed
            for (u8 i = 0; i < heapSizesMB.size(); ++i)
                if (heapSizesMB[i] == currentHeapMB) { initialStep = i; break; }
            
            auto lastSliderMB = std::make_shared<u32>(currentHeapMB);
            
            heapTrackbar->setSimpleCallback([this, systemMemoryHeader, freeRamMB, lastSliderMB, heapSizesMB](s16 value, s16 index) {
                // Deduplicated: update RAM header display from a free-RAM value
                const auto updateRamDisplay = [&](float freeMB) {
                    char buf[24];
                    snprintf(buf, sizeof(buf), "%.2f MB %s", freeMB, FREE.c_str());
                    const char* color = freeMB >= 9.0f ? "healthy_ram" : (freeMB >= 5.0f ? "neutral_ram" : "bad_ram");
                    systemMemoryHeader->setValue(buf, getRawColor(color, tsl::infoTextColor));
                };
            
                if (index < 0 || static_cast<size_t>(index) >= heapSizesMB.size()) return;
                const u32 newMB = heapSizesMB[index];
                const u64 newHeapBytes = mbToBytes(newMB);
            
                const u32 previousSliderMB = *lastSliderMB;
                if (newMB == previousSliderMB) return;
            
                const u32 oldMB = bytesToMB(static_cast<u64>(currentHeapSize));
                const float freeAfterHeapMB = freeRamMB + static_cast<float>(oldMB) - static_cast<float>(newMB);
            
                // Reject if growing beyond safe threshold
                if (newMB > oldMB) {
                    constexpr float SAFETY_MARGIN_MB = 5.0f;
                    if (static_cast<float>(newMB) > (freeRamMB + static_cast<float>(oldMB) - SAFETY_MARGIN_MB)) {
                        updateRamDisplay(freeAfterHeapMB);
                        if (tsl::notification)
                            tsl::notification->showNow(NOTIFY_HEADER + NOT_ENOUGH_MEMORY, 23);
                        this->exitOnBack = false;
                        *lastSliderMB = newMB;
                        return;
                    }
                }
            
                const OverlayHeapSize newHeapSize = static_cast<OverlayHeapSize>(newHeapBytes);
                setOverlayHeapSize(newHeapSize);
                this->exitOnBack = (currentHeapSize != newHeapSize);
            
                updateRamDisplay(freeAfterHeapMB);
                *lastSliderMB = newMB;
            
                // One notice per move: the lowest feature lost going down, the highest gained
                // going up. Full colour needs more than 8 MB (furtherExpandedMemory).
                if (tsl::notification) {
                    if (newMB < previousSliderMB) {
                        if (previousSliderMB >= 6 && newMB < 6)
                            tsl::notification->showNow(NOTIFY_HEADER + WALLPAPER_SUPPORT_DISABLED, 23);
                        else if (previousSliderMB > 8 && newMB <= 8)
                            tsl::notification->showNow(NOTIFY_HEADER + FULL_COLOR_SUPPORT_DISABLED, 23);
                        //else if (previousSliderMB >= 4 && newMB < 4)
                        //    tsl::notification->showNow(NOTIFY_HEADER + SOUND_SUPPORT_DISABLED, 23);
                    } else {
                        if (previousSliderMB <= 8 && newMB > 8)
                            tsl::notification->showNow(NOTIFY_HEADER + FULL_COLOR_SUPPORT_ENABLED, 23);
                        else if (previousSliderMB < 6 && newMB >= 6)
                            tsl::notification->showNow(NOTIFY_HEADER + WALLPAPER_SUPPORT_ENABLED, 23);
                        //else if (previousSliderMB < 4 && newMB >= 4)
                        //    tsl::notification->showNow(NOTIFY_HEADER + SOUND_SUPPORT_ENABLED, 23);
                    }
                }
            });
            
            heapTrackbar->setProgress(initialStep);
            heapTrackbar->disableClickAnimation();
            list->addItem(heapTrackbar);
        #endif

            addGap(list, 12);

            // Add an "Exit Overlay System" menu item
            addHoldItem(list, EXIT_OVERLAY_SYSTEM, kHoldExitOverlaySystem);

        } else if (dropdownSelection == "toolsMenu") {
            // Tools page (right side of System). Every tool is hold-to-execute.
            addHeader(list, TOOLS);

            // Same order as HoldAction, starting at kHoldRestoreDefaults
            static const std::string* const kTools[5][2] = {
                { &RESTORE_DEFAULTS, &RESTORE_DEFAULTS_INFO },
                { &RESTORE_ROOT_PKG, &RESTORE_ROOT_PKG_INFO },
                { &CLEAN_INIS,       &CLEAN_INIS_INFO },
                { &DOT_CLEAN_SD,     &DOT_CLEAN_SD_INFO },
                { &NTP_SYNC_TIME,    &NTP_SYNC_TIME_INFO },
            };

            // Each description is a table without a background: the info symbol in the left
            // column and the text in the right one, so wrapped lines stay aligned with the text.
            // The text starts where it would after the symbol in a notification (13 is the
            // left column's x in drawTable).
            const std::vector<std::vector<std::string>> noData;
            const size_t textX = 13 + static_cast<size_t>(tsl::gfx::calculateStringWidth(NOTIFY_HEADER, 16, false));
            for (u32 i = 0; i < 5; ++i) {
                addHoldItem(list, *kTools[i][0], static_cast<u8>(kHoldRestoreDefaults + i), false);
                std::vector<std::string> symbol = { NOTIFY_HEADER }, text = { *kTools[i][1] };
                drawTable(list, noData, symbol, text, textX, 26, 26, 4, "warning", "warning", "warning", LEFT_STR,
                          true, false, false, true, AUTO_STR);
            }

        } else if (dropdownSelection == "themeMenu") {
            addHeader(list, THEME);
            std::string currentTheme = parseValueFromIniSection(ULTRAHAND_CONFIG_INI_PATH, ULTRAHAND_PROJECT_NAME, "current_theme");
            currentTheme = currentTheme.empty() ? DEFAULT_STR : currentTheme;
            auto* listItem = new tsl::elm::ListItem(DEFAULT);
            listItem->setRadioSelector();
            if (currentTheme == DEFAULT_STR) {
                listItem->setValue(CHECKMARK_SYMBOL);
                lastSelectedListItem = listItem;
            }
            listItem->setClickListener([defaultTheme = THEMES_PATH + "default.ini", listItem](uint64_t keys) {
                return selectTheme(keys, DEFAULT_STR, defaultTheme, listItem);
            });
            list->addItem(listItem);

            filesList = getFilesListByWildcards(THEMES_PATH + "*.ini");
            std::sort(filesList.begin(), filesList.end());

            std::string themeName;
            for (const auto& themeFile : filesList) {
                themeName = getNameFromPath(themeFile);
                dropExtension(themeName);
                if (themeName == DEFAULT_STR) continue;

                listItem = new tsl::elm::ListItem(themeName);
                listItem->setRadioSelector();
                if (themeName == currentTheme) {
                    listItem->setValue(CHECKMARK_SYMBOL);
                    lastSelectedListItem = listItem;
                }
                listItem->setClickListener([themeName, themeFile, listItem](uint64_t keys) {
                    return selectTheme(keys, themeName, themeFile, listItem);
                });
                list->addItem(listItem);
            }
            filesList.clear();
            filesList.shrink_to_fit();
        } else if (dropdownSelection == "soundsMenu") {
            addHeader(list, SOUNDS);
            std::string currentSounds = parseValueFromIniSection(ULTRAHAND_CONFIG_INI_PATH, ULTRAHAND_PROJECT_NAME, "current_sounds");
            if (currentSounds.empty()) {
                if (isFile(SOUNDS_PATH + "default.zip") && ult::Audio::allSoundsExist())
                    currentSounds = DEFAULT_STR;
                else
                    currentSounds = OPTION_SYMBOL;
            }
            auto* listItem = new tsl::elm::SilentListItem(OPTION_SYMBOL);
            listItem->setRadioSelector();
            if (currentSounds == OPTION_SYMBOL) {
                listItem->setValue(CHECKMARK_SYMBOL);
                lastSelectedListItem = listItem;
            }
            listItem->setClickListener([listItem](uint64_t keys) {
                if (runningInterpreter.load(acquire)) return false;
        
                if ((keys & KEY_A && !(keys & ~KEY_A & ALL_KEYS_MASK))) {
                    setUltrahandConfig("current_sounds", OPTION_SYMBOL);
                    deleteFileOrDirectoryByPattern(LOADED_SOUNDS_PATH+"*.wav");
                    ult::Audio::unloadAllSounds({});

                    setUltrahandConfig("sound_effects", FALSE_STR);
                    useSoundEffects = false;
                    
                    updateSelectionUI(listItem, OPTION_SYMBOL);
                    return true;
                }
                return false;
            });
            list->addItem(listItem);
        
            filesList = getFilesListByWildcards(SOUNDS_PATH + "*.zip");
            std::sort(filesList.begin(), filesList.end());
        
            for (auto it = filesList.begin(); it != filesList.end(); ++it) {
                if (getNameFromPath(*it) == "default.zip") {
                    std::swap(*it, filesList.front());
                    break;
                }
            }
        
            std::string soundsName;
            for (const auto& soundsFile : filesList) {
                soundsName = getNameFromPath(soundsFile);
                dropExtension(soundsName);
        
                // The default pack shown in the UI language (soundsName stays the config value)
                const std::string& shownName = (soundsName == DEFAULT_STR) ? DEFAULT : soundsName;
                tsl::elm::ListItem* listItem = new tsl::elm::SilentListItem(shownName);
                listItem->setRadioSelector();
                if (soundsName == currentSounds) {
                    listItem->setValue(CHECKMARK_SYMBOL);
                    lastSelectedListItem = listItem;
                }
                listItem->setClickListener([soundsName, shownName, soundsFile, listItem](uint64_t keys) {
                    if (runningInterpreter.load(acquire)) return false;
        
                    if ((keys & KEY_A && !(keys & ~KEY_A & ALL_KEYS_MASK))) {
                        
                        setUltrahandConfig("current_sounds", soundsName);
                        deleteFileOrDirectoryByPattern(LOADED_SOUNDS_PATH+"*.wav");
                        unzipFile(soundsFile, LOADED_SOUNDS_PATH);
                        
                        setUltrahandConfig("sound_effects", TRUE_STR);
                        useSoundEffects = true;

                        if (!ult::Audio::m_initialized)
                            ult::Audio::initialize();
                        reloadSoundCacheNow.store(true, std::memory_order_release);
                        triggerEnterFeedback();

                        updateSelectionUI(listItem, shownName);
                        return true;
                    }
                    return false;
                });
                list->addItem(listItem);
            }
        
            filesList.clear();
            filesList.shrink_to_fit();
        } else if (dropdownSelection == "wallpaperMenu") {
            // Header: "Wallpaper | <filter> | Y <next filter>", i.e. what is listed and what Y
            // switches to (All, Videos, Images, then All again; see handleInput).
            const u8 filter = wallpaperFilter();
            const std::string* const filterNames[3] = { &ALL, &VIDEOS, &IMAGES };
            const std::string divider = " " + DIVIDER_SYMBOL + " ";
            addHeader(list, WALLPAPER + divider + *filterNames[filter] + divider + "\uE0E3 " + *filterNames[(filter + 1) % 3]);
            // current_wallpaper: the file name ("blue.png"); older configs: the name alone.
            std::string current = parseValueFromIniSection(ULTRAHAND_CONFIG_INI_PATH, ULTRAHAND_PROJECT_NAME, "current_wallpaper");
            const bool legacyName = !current.empty() && !isWallpaperFileName(current);
            s_wallpaperName = current;
            m_wallItems.clear();
            lastSelectedListItem = nullptr;    // the selected wallpaper may be filtered out
            lastSelectedListItemFooter.clear();

            auto* listItem = new tsl::elm::ListItem(OPTION_SYMBOL);
            listItem->setRadioSelector();
            if (current.empty()) {
                listItem->setValue(CHECKMARK_SYMBOL);
                lastSelectedListItem = listItem;
            }

            listItem->setClickListener([this, listItem](uint64_t keys) {
                if (runningInterpreter.load(acquire)) return false;

                if ((keys & KEY_A && !(keys & ~KEY_A & ALL_KEYS_MASK))) {
                    setUltrahandConfig("current_wallpaper", "");
                    ult::currentWallpaperName.clear();          // black level 0 on the reload
                    s_wallpaperName.clear();
                    updateWallpaperFooter();
                    deleteFileOrDirectory(WALLPAPER_PATH);
                    setAnimatedWallpaper("");
                    ult::anim::clearState();
                    setGlassAside(false, false);                // glass back (the reload below)
                    reloadWallpaper();
                    if (lastSelectedListItem)
                        lastSelectedListItem->setValue(lastSelectedListItemFooter);   // its type icon ("" for this item)
                    if (selectedListItem)
                        selectedListItem->setValue(OPTION_SYMBOL);
                    listItem->setValue(CHECKMARK_SYMBOL);
                    lastSelectedListItem = listItem;
                    lastSelectedListItemFooter.clear();
                    //tsl::shiftItemFocus(listItem);
                    if (lastSelectedListItem)
                        lastSelectedListItem->triggerClickAnimation();
                    return true;
                }
                return false;
            });
            list->addItem(listItem);
            m_wallItems.emplace_back(listItem, std::string());

            // Images: .rgba and .png (a name that is both: the .rgba). Videos: .uaw. Sorted by
            // file name, so an image and a video with the same name are both listed.
            filesList.clear();
            if (filter != 1) {                                    // images: All, Images
                filesList = getFilesListByWildcards(WALLPAPERS_PATH + "*.rgba");
                std::sort(filesList.begin(), filesList.end());
                const size_t rgbaCount = filesList.size();
                std::string asRgba;
                for (auto& file : getFilesListByWildcards(WALLPAPERS_PATH + "*.png")) {
                    asRgba.assign(file, 0, file.size() - 3); asRgba += "rgba";
                    if (!std::binary_search(filesList.begin(), filesList.begin() + rgbaCount, asRgba))
                        filesList.push_back(std::move(file));
                }
            }
            if (filter != 2) {                                    // videos: All, Videos
                for (auto& file : getFilesListByWildcards(WALLPAPERS_PATH + "*.uaw"))
                    filesList.push_back(std::move(file));
            }
            std::sort(filesList.begin(), filesList.end());
            m_wallItems.reserve(filesList.size() + 1);

            std::string selectedFile;   // the selected wallpaper's file, if listed
            for (const auto& wallpaperFile : filesList) {
                const std::string fileName = getNameFromPath(wallpaperFile);
                std::string wallpaperName = fileName;
                dropExtension(wallpaperName);
                if (wallpaperName == DEFAULT_STR) continue;

                // Type icon beside the radio mark, like the language codes in the Language
                // menu: video for an animated wallpaper (.uaw), picture for a still one. The
                // value is the icon, plus " " + CHECKMARK_SYMBOL on the selected item.
                const std::string& typeIcon = (fileName.size() > 4 && fileName.compare(fileName.size() - 4, 4, ".uaw") == 0)
                                              ? VIDEO_SYMBOL : PICTURE_SYMBOL;
                listItem = new tsl::elm::ListItem(wallpaperName);
                listItem->setRadioLabelSelector();
                listItem->setValue(typeIcon);
                if (selectedFile.empty() && (legacyName ? wallpaperName == current : fileName == current)) {
                    selectedFile = fileName;
                    listItem->setValue(typeIcon + " " + CHECKMARK_SYMBOL);
                    lastSelectedListItem = listItem;
                    lastSelectedListItemFooter = typeIcon;
                }
                // (only the path is kept per item: the names are taken from it on a click)
                listItem->setClickListener([this, wallpaperFile, listItem, &typeIcon](uint64_t keys) {
                    if (runningInterpreter.load(acquire)) return false;

                    if ((keys & KEY_A && !(keys & ~KEY_A & ALL_KEYS_MASK))) {
                        const std::string fileName = getNameFromPath(wallpaperFile);
                        std::string wallpaperName = fileName;
                        dropExtension(wallpaperName);
                        // A PNG is decoded once into wallpaper.rgba (the copy an .rgba gets)
                        // and into memory in the same pass, so every later load is the usual
                        // .rgba read. An unsupported PNG changes nothing.
                        auto hasExt = [&](const char* ext) {
                            const size_t n = strlen(ext);
                            return wallpaperFile.size() > n && wallpaperFile.compare(wallpaperFile.size() - n, n, ext) == 0;
                        };
                        const bool isPng = hasExt(".png"), isAnim = hasExt(".uaw");
                        #if USING_LIVE_LOGGING_DIRECTIVE
                        const u64 t0 = ult::glassLog ? armGetSystemTick() : 0;
                        #endif
                        bool ok = true;
                        // The reload below picks up this wallpaper's adjustments (wallpaper.ini).
                        const std::string prevName = ult::currentWallpaperName;
                        ult::currentWallpaperName = fileName;
                        setGlassAside(true, false);                // glass aside: the load below shows it
                        if (isAnim) {
                            // Animated: played from the wallpapers folder (nothing copied); the
                            // link file names it, and no still wallpaper may shadow it.
                            deleteFileOrDirectory(WALLPAPER_PATH);
                            setAnimatedWallpaper(wallpaperFile);   // wallpaper.ini [wallpaper] animated=
                            ult::anim::clearState();               // a newly chosen .uaw starts at frame 0
                            reloadWallpaper();
                        } else if (isPng) {
                            ok = setWallpaperFromPng(wallpaperFile);   // refused: nothing changed
                            if (ok) {
                                setAnimatedWallpaper("");
                                ult::anim::clearState();
                            }
                        } else {
                            setAnimatedWallpaper("");
                            ult::anim::clearState();
                            copyFileOrDirectory(wallpaperFile, WALLPAPER_PATH);
                            copyPercentage.store(-1, release);
                            reloadWallpaper();
                        }
                        #if USING_LIVE_LOGGING_DIRECTIVE
                        if (ult::glassLog)   // whole switch (file + load): PNG vs .rgba
                            ult::glass::live::log("wallpaper: switched to %s (%s) in %lu us", wallpaperName.c_str(),
                                                  isAnim ? ".uaw" : isPng ? (ok ? "PNG" : "PNG rejected") : ".rgba",
                                                  (unsigned long)(armTicksToNs(armGetSystemTick() - t0) / 1000));
                        #endif
                        if (!ok) ult::currentWallpaperName = prevName;   // unchanged wallpaper
                        loadWallpaperAdjust(ult::currentWallpaperName);
                        ult::syncWallpaperAdjust();   // covers a refused load (a successful one already applied them)
                        if (!ok) {                                 // refused: nothing changes, and the
                            if (s_wallpaperName.empty()) setGlassAside(false);   // glass returns if "none" stays selected
                            return true;
                        }
                        setUltrahandConfig("current_wallpaper", fileName);
                        s_wallpaperName = fileName;
                        updateWallpaperFooter();
                        if (lastSelectedListItem)
                            lastSelectedListItem->setValue(lastSelectedListItemFooter);   // back to its type icon
                        if (selectedListItem)
                            selectedListItem->setValue(wallpaperName);
                        listItem->setValue(typeIcon + " " + CHECKMARK_SYMBOL);
                        lastSelectedListItem = listItem;
                        lastSelectedListItemFooter = typeIcon;
                        //tsl::shiftItemFocus(listItem);
                        if (selectedListItem)
                            lastSelectedListItem->triggerClickAnimation();
                        return true;
                    }
                    return false;
                });
                list->addItem(listItem);
                m_wallItems.emplace_back(listItem, fileName);
            }
            filesList.clear();
            filesList.shrink_to_fit();
            if (legacyName && !selectedFile.empty()) {     // store it as a file name from now on
                current = selectedFile;
                s_wallpaperName = ult::currentWallpaperName = current;
                setUltrahandConfig("current_wallpaper", current);
            }
            setGlassAside(!s_wallpaperName.empty());   // (no-op on a rebuild: Y, page switch)

            // Cursor: after Y or coming back from the settings page, the item it was on if this
            // list has it. Otherwise the selected wallpaper ("" is the "none" item), or, when the
            // filter hides it, whichever neighbour in name order shares the longer prefix (ties
            // go to the next one).
            size_t target = 0;
            bool kept = false;
            if (s_wallJumpSet) {
                s_wallJumpSet = false;
                for (size_t i = 0; i < m_wallItems.size(); ++i)
                    if (m_wallItems[i].second == s_wallJumpFile) { target = i; kept = true; break; }
                s_wallJumpFile.clear();
            }
            const std::string& key = selectedFile.empty() ? current : selectedFile;
            if (!kept && !key.empty() && m_wallItems.size() > 1) {
                size_t i = 1;
                while (i < m_wallItems.size() && m_wallItems[i].second < key) ++i;
                if (i == m_wallItems.size()) target = i - 1;
                else if (i == 1 || m_wallItems[i].second == key) target = i;
                else {
                    auto shared = [&key](const std::string& s) {
                        size_t n = 0;
                        while (n < s.size() && n < key.size() && s[n] == key[n]) ++n;
                        return n;
                    };
                    target = shared(m_wallItems[i - 1].second) > shared(m_wallItems[i].second) ? i - 1 : i;
                }
            }
            const auto* item = static_cast<const tsl::elm::ListItem*>(m_wallItems[target].first);
            m_wallJumpText = item->getText();
            m_wallJumpValue = item->getValue();
        } else if (dropdownSelection == "wallpaperSettingsMenu") {
            // The selected wallpaper's Light and Color adjustments, matching the Ultrahand
            // Wallpaper designer (-100..100 here is its -1..1). Drawn live while sliding and saved
            // to wallpaper.ini [<wallpaper>] on release, A or touch end, only if the value changed.
            const std::string* const labels[ult::WA_COUNT] = {
                &EXPOSURE, &BRIGHTNESS, &HIGHLIGHTS, &SHADOWS, &CONTRAST, &BLACK_POINT,
                &SATURATION, &VIBRANCE, &WARMTH, &TINT
            };
            // Y on a trackbar resets it to 0 (handleInput), as the headers say.
            const std::string resetHint = " " + DIVIDER_SYMBOL + " \uE0E3 " + RESET;
            s_wallBarsOwner = this;
            for (u32 i = 0; i < ult::WA_COUNT; ++i) {
                if (i == ult::WA_EXPOSURE)   addHeader(list, LIGHT + resetHint);
                if (i == ult::WA_SATURATION) {
                    addHeader(list, COLOR + resetHint);
                    // Transparency: the wallpaper's own alpha instead of the theme's. It only
                    // changes how the frame is composed (no re-bake), so it updates live.
                    auto* bar = new tsl::elm::TrackBarV2(TRANSPARENCY, "", 0, 15, "", nullptr, nullptr, {}, "",
                                                         false, false, -1, false, true);
                    const s8 own = ult::wallpaperAlpha.load(std::memory_order_relaxed);
                    const s8 cur = own < 0 ? ult::kDefaultWallpaperAlpha : own;
                    bar->setValueAndIndex(15 - cur);
                    s_wallAlphaSaved = cur;
                    bar->setSimpleCallback([bar](s16 value, s16) {
                        const s8 alpha = static_cast<s8>(15 - std::max<s16>(0, std::min<s16>(value, 15)));
                        ult::wallpaperAlpha.store(alpha, std::memory_order_relaxed);
                        if (bar->isFinalUpdate()) saveWallpaperAlpha(alpha);
                    });
                    s_wallAlphaBar = bar;
                    list->addItem(bar);
                }
                // executeOnEveryTick runs the preview callback on every step of a drag or held
                // d-pad; wallpaper.ini is still written once per change. Contrast stops at -99
                // because -100 flattens the picture to a single grey.
                const s16 minValue = (i == ult::WA_CONTRAST) ? -99 : -100;
                auto* bar = new tsl::elm::TrackBarV2(*labels[i], "", minValue, 100, "", nullptr, nullptr, {}, "",
                                                     false, false, -1, false, true);
                const s16 cur = ult::wallpaperAdjust[i].load(std::memory_order_relaxed);
                bar->setValueAndIndex(cur);
                s_wallSaved[i] = cur;
                bar->setSimpleCallback([bar, i](s16 value, s16) {
                    // First change on this page: restore the plain wallpaper and start the live preview.
                    if (value != ult::wallpaperAdjust[i].load(std::memory_order_relaxed)) ult::beginWallpaperAdjustEdit();
                    ult::wallpaperAdjust[i].store(static_cast<s8>(value), std::memory_order_relaxed);
                    if (bar->isFinalUpdate()) saveWallpaperAdjust(i, value);
                });
                s_wallBars[i] = bar;
                list->addItem(bar);
            }
        } else if (dropdownSelection == "widgetMenu") {
            // (states already loaded at startup)
            static const ToggleRow kItems[] = {
                { &CLOCK,             &hideClock,          "hide_clock",           false, kNoIniRead | kInvert },
                { &SOC_TEMPERATURE,   &hideSOCTemp,        "hide_soc_temp",        false, kNoIniRead | kInvert },
                { &PCB_TEMPERATURE,   &hidePCBTemp,        "hide_pcb_temp",        false, kNoIniRead | kInvert },
                { &BATTERY,           &hideBattery,        "hide_battery",         false, kNoIniRead | kInvert },
                { &BACKDROP,          &hideWidgetBackdrop, "hide_widget_backdrop", false, kNoIniRead | kInvert },
                { &BORDER,            &hideWidgetBorder,   "hide_widget_border",   false, kNoIniRead | kInvert },
            };
            static const ToggleRow kSettings[] = {
                { &DYNAMIC_BORDER,    &dynamicWidgetBorder,    "dynamic_widget_border",    false, kNoIniRead },
                { &DYNAMIC_TEMPS,     &dynamicWidgetColors,    "dynamic_widget_colors",    false, kNoIniRead },
                { &CENTER_ALIGNMENT,  &centerWidgetAlignment,  "center_widget_alignment",  false, kNoIniRead },
                { &EXTENDED_BACKDROP, &extendedWidgetBackdrop, "extended_widget_backdrop", false, kNoIniRead | kInvert },
            };
            addHeader(list, WIDGET_ITEMS);
            addToggleRows(list, nullptr, kItems);

            addHeader(list, WIDGET_SETTINGS);
            addToggleRows(list, nullptr, kSettings);

        } else if (dropdownSelection == "notificationsMenu") {
            // Load INI section once instead of 14 separate file reads
            const auto ultrahandSection = getKeyValuePairsFromSection(ULTRAHAND_CONFIG_INI_PATH, ULTRAHAND_PROJECT_NAME);

            static const ToggleRow kNotifications[] = {
                { &SILENCE_NOTIFICATIONS, &silenceNotifications,    "silence_notifications",        false, 0 },
                { &STARTUP_NOTIFICATION,  &useStartupNotification,  "startup_notification",         true,  0 },
                { &API_NOTIFICATIONS,     &useNotifications,        "notifications",                true,  0 },
                { &API_TOGGLE_HOTKEY,     &useNotificationsHotkey,  "notifications_hotkey",         true,  0 },
                { &SWITCH_2_STYLE,        &useSwitch2Notifications, "notifications_switch_2_style", true,  0 },
                { &COMPACT_SIZE,          &useCompactNotifications, "notifications_compact_size",   COMPACT_NOTIFICATIONS_DEFAULT, 0 },
            };
            s_compactSizeItem = nullptr;
            addHeader(list, NOTIFICATION_SETTINGS);
            addToggleRows(list, &ultrahandSection, kNotifications);

            // Max Notifications trackbar
            {
                const auto maxNotifIt = ultrahandSection.find("max_notifications");   // (section loaded above)
                const std::string maxNotifIniStr = maxNotifIt != ultrahandSection.end() ? maxNotifIt->second : std::string();
                // The last one (every slot there is, and the default): as many as fit on the screen
                const int sliderMax = tsl::NotificationPrompt::MAX_VISIBLE;
                const int maxNotifCurrent = maxNotifIniStr.empty() ? sliderMax
                                          : std::max(1, std::min(ult::stoi(maxNotifIniStr), sliderMax));

                std::vector<std::string> notifLabels;
                for (int i = 1; i < sliderMax; ++i)
                    notifLabels.push_back(std::to_string(i));
                notifLabels.push_back(UNCAPPED);
                auto* notifTrackbar = new tsl::elm::NamedStepTrackBarV2(
                    MAX_SLOTS,
                    "",
                    notifLabels,
                    nullptr, nullptr, {}, "",
                    true,
                    false
                );

                // Set callback FIRST so setProgress uses the correct value range
                notifTrackbar->setSimpleCallback([](s16 /*value*/, s16 index) {
                    const int newVal = static_cast<int>(index) + 1;
                    const int maxAllowed = tsl::NotificationPrompt::MAX_VISIBLE;
                    const int clamped = std::max(1, std::min(newVal, maxAllowed));
                    setUltrahandConfig("max_notifications", std::to_string(clamped));
                    tsl::maxNotifications = clamped;
                });

                // Set progress AFTER callback so StepTrackBarV2::setProgress takes the simpleCallback branch
                notifTrackbar->setProgress(static_cast<u8>(maxNotifCurrent - 1));
                notifTrackbar->disableClickAnimation();

                //addHeader(list, "Max Notifications");
                addGap(list, 12);
                list->addItem(notifTrackbar);
            }

            {
                addHeader(list, USER_GUIDE);
                
                std::vector<std::string> sectionLines = {
                    DISMISS_NOTIFICATION,
                    API_TOGGLE,
                };
                
                std::vector<std::string> infoLines = {
                    "\uE0B6 ("+CLICK+")\uE058 ("+TAP+")",
                    "\uE0B6 ("+HOLD_FOR_4S+")",
                };
                
                size_t maxInfoWidth = 0;
                for (const auto& s : infoLines)
                    maxInfoWidth = std::max(maxInfoWidth, static_cast<size_t>(tsl::gfx::calculateStringWidth(s, 16, false)));
                
                std::vector<std::vector<std::string>> dummyTableData;
                drawTable(list, dummyTableData, sectionLines, infoLines,
                    static_cast<size_t>(tsl::cfg::FramebufferWidth) - 90 - maxInfoWidth,
                    20, 9, 4);
            }

        } else if (dropdownSelection == "miscMenu") {
            // Load INI section once instead of 14 separate file reads
            const auto ultrahandSection = getKeyValuePairsFromSection(ULTRAHAND_CONFIG_INI_PATH, ULTRAHAND_PROJECT_NAME);
            auto getBoolValue = [&](const char* key, bool defaultValue = false) -> bool {
                return iniBool(ultrahandSection, key, defaultValue);
            };

            static const ToggleRow kInput[] = {
                { &LAUNCH_COMBOS,    &useLaunchCombos,    "launch_combos",    true, 0 },
                { &SWIPE_TO_OPEN,    &useSwipeToOpen,     "swipe_to_open",    true, 0 },
            #ifdef ULTRAHAND_OUNCE_BACKEND
                { &HOLD_C_TO_OPEN,   &useHoldCToOpen,     "ounce_chat_hold_ms", true, kNoIniRead },   // (a time, 0 = off)
            #endif
                { &HOME_SHORTCUT,    &useHomeShortcut,    "home_shortcut",    true, 0 },
                { &STICK_NAVIGATION, &useStickNavigation, "stick_navigation", true, 0 },
            };
        #ifdef ULTRAHAND_OUNCE_BACKEND
            {
                const auto it = ultrahandSection.find("ounce_chat_hold_ms");
                useHoldCToOpen = it == ultrahandSection.end() || ult::stoi(it->second) > 0;
            }
        #endif
            addHeader(list, INPUT_SETTINGS);
            addToggleRows(list, &ultrahandSection, kInput);
            {   // Defaults come from the pre-2.6.0 "haptic_feedback" key if it exists
                const ToggleRow haptics[] = {
                    { &BUTTON_HAPTICS, &useButtonHaptics, "button_haptics", getBoolValue("haptic_feedback", false), 0 },
                    { &TOUCH_HAPTICS,  &useTouchHaptics,  "touch_haptics",  getBoolValue("haptic_feedback", true),  0 },
                };
                addToggleRows(list, &ultrahandSection, haptics);
            }
            //usePageRecall = getBoolValue("page_recall", true); // TRUE_STR default
            //createToggleListItem(list, PAGE_RECALL, usePageRecall, "page_recall");
            //useLaunchRecall = getBoolValue("launch_recall", true); // TRUE_STR default
            //createToggleListItem(list, LAUNCH_RECALL, useLaunchRecall, "launch_recall");

            std::vector<std::string> holdLabels = {"0.5s", "1.0s", "1.5s", "2.0s", "2.5s", "3.0s", "3.5s", "4.0s", "4.5s", "5.0s"};
            auto* holdDurationTrackbar = new tsl::elm::NamedStepTrackBarV2(
                HOLD_DURATION,
                "",
                holdLabels,
                nullptr, nullptr, {}, "",
                true,
                false
            );
            holdDurationTrackbar->setSimpleCallback([](s16 /*value*/, s16 index) {
                u32 newVal = (index + 1) * 500;
                holdDurationMs = newVal;
                setUltrahandConfig("hold_duration", std::to_string(newVal));
            });
            {
                auto it = ultrahandSection.find("hold_duration");
                const u32 storedMs = (it != ultrahandSection.end() && !it->second.empty())
                    ? static_cast<u32>(std::max(500, std::min(ult::stoi(it->second), 5000)))
                    : 2000u;
                holdDurationMs = storedMs;
                const u8 progress = static_cast<u8>(std::min((storedMs / 500u) - 1u, 9u));
                holdDurationTrackbar->setProgress(progress);
                holdDurationTrackbar->disableClickAnimation();
            }
            list->addItem(holdDurationTrackbar);

            static const ToggleRow kUserGuide[] = {
                { &USER_GUIDE, &hideUserGuide, "hide_user_guide", false, kInvert | kReloadMenu | kReloadMenu2 },
            };
            static const ToggleRow kMenu[] = {
                { &INLINE_PACKAGES,    &useInlinePackages,   "inline_packages",    false, kReloadMenu | kReloadMenu2 },
                { &ROOT_PACKAGE_FIRST, &useRootPackageFirst, "root_package_first", false, kReloadMenu | kReloadMenu2 },
                { &PAGE_SWAP,     &usePageSwap,  "page_swap",     false, kReloadMenu },
                { &SINGLE_PAGE,   &useSinglePage, "single_page",  false, kReloadMenu | kReloadMenu2 },
                { &SHOW_HIDDEN,   &hideHidden,   "hide_hidden",   false, kInvert | kReloadMenu },
                { &SHOW_DELETE,   &hideDelete,   "hide_delete",   false, kInvert },
            };
            static const ToggleRow kUnsupported[] = {
                { &SHOW_UNSUPPORTED, &hideUnsupported, "hide_unsupported", false, kInvert | kReloadMenu | kReloadMenu2 },
            };
            static const ToggleRow kFeatures[] = {
                { &OPAQUE_SCREENSHOTS, &useOpaqueScreenshots, "opaque_screenshots", true, 0 },
                { &NTP_SYNC_DOWNLOADS, &useAutoNTPSync,       "auto_ntp_sync",      true, 0 },
            // (Switch 2: HiDPI Mode (hidpi, on) has no toggle here, so it stays at its default;
            //  config.ini can still set it)
            };
            addHeader(list, MENU_SETTINGS);
            addToggleRows(list, &ultrahandSection, kUserGuide);
            rightAlignmentState = useRightAlignment = getBoolValue("right_alignment"); // FALSE_STR default
            createToggleListItem(list, RIGHT_SIDE_MODE, useRightAlignment, "right_alignment");
            s_rootPackageFirstItem = nullptr;
            addToggleRows(list, &ultrahandSection, kMenu);
            if (requiresLNY2) addToggleRows(list, &ultrahandSection, kUnsupported);

            addHeader(list, FEATURE_SETTINGS);
            addToggleRows(list, &ultrahandSection, kFeatures);
            {
                // Master Volume: A goes Both -> Docked -> Handheld -> Both (see setMasterVolumeMode)
                static const std::string* const kMvLabel[] = { &BOTH, &HANDHELD, &DOCKED };   // by mode
                auto* mvItem = new tsl::elm::ListItem(MASTER_VOLUME,
                    *kMvLabel[ult::masterVolumeMode.load(std::memory_order_acquire) % 3], true);
                mvItem->setClickListener([mvItem](uint64_t keys) {
                    if (runningInterpreter.load(std::memory_order_acquire) ||
                        !((keys & KEY_A) && !(keys & ~KEY_A & ALL_KEYS_MASK)))
                        return false;
                    static constexpr u8 kNext[] = { ult::MasterVolumeDocked, ult::MasterVolumeBoth, ult::MasterVolumeHandheld };
                    const u8 mode = kNext[ult::masterVolumeMode.load(std::memory_order_acquire) % 3];
                    setMasterVolumeMode(mode);
                    mvItem->setValue(*kMvLabel[mode]);
                    triggerRumbleClick.store(true, std::memory_order_release);
                    triggerOnSound.store(true, std::memory_order_release);
                    signalFeedback();
                    return true;
                });
                list->addItem(mvItem);
            }

        } else if (dropdownSelection == "themeSettingsMenu") {
            // Theme, right page (left page: the theme list, "themeMenu"). Only reached by
            // the page switch, which clears lastSelectedListItem.
            // Load INI section once instead of 14 separate file reads
            const auto ultrahandSection = getKeyValuePairsFromSection(ULTRAHAND_CONFIG_INI_PATH, ULTRAHAND_PROJECT_NAME);

            static const ToggleRow kTheme[] = {
                { &UNIFORM_LOGO,         &useUniformLogo,        "uniform_logo",    false, 0 },
                { &DYNAMIC_LOGO,         &useDynamicLogo,        "dynamic_logo",    false, 0 },
                { &DYNAMIC_TABLES,       &useDynamicTableColors, "dynamic_tables",  true,  0 },
                { &TEXT_BORDER,          &useTextBorder,         "text_border",     true,  0 },
                { &BOTTOM_LINE,          &useBottomLine,         "bottom_line",     false, 0 },
                { &DIVIDER_LINES,        &useDividerLines,       "divider_lines",   false, 0 },
                { &EDGE_LINE,            &useEdgeLine,           "edge_line",       false, 0 },
                { &SELECTION_BACKGROUND, &useSelectionBG,        "selection_bg",    true,  kReloadMenu },
                { &SELECTION_TEXT,       &useSelectionText,      "selection_text",  false, kReloadMenu },
                { &SELECTION_VALUE,      &useSelectionValue,     "selection_value", false, kReloadMenu },
                { &SWITCH_2_STYLE,       &useSwitch2Style,       "switch_2_style",  true,  0 },
            };
            static const ToggleRow kLabelColors[] = {
                { &IN_PACKAGE_TITLES,     &useInPackageTitles,      "in_package_titles",     false, kReloadMenu },
                { &LIBULTRAHAND_TITLES,   &useLibultrahandTitles,   "libultrahand_titles",   false, kReloadMenu },
                { &LIBULTRAHAND_VERSIONS, &useLibultrahandVersions, "libultrahand_versions", true,  kReloadMenu },
                { &PACKAGE_TITLES,        &usePackageTitles,        "package_titles",        false, kReloadMenu },
                { &PACKAGE_VERSIONS,      &usePackageVersions,      "package_versions",      true,  kReloadMenu },
            };
            addHeader(list, THEME_SETTINGS);
            s_dynamicLogoItem = nullptr;
            addToggleRows(list, &ultrahandSection, kTheme);

            // Which versions are shown (and how), next to the colours they're shown in
            static const ToggleRow kVersions[] = {
                { &ULTRAHAND_VERSION, &useUltrahandVersion, "ultrahand_version",     false, 0 },
                { &OVERLAY_VERSIONS,  &hideOverlayVersions, "hide_overlay_versions", false, kInvert | kReloadMenu },
                { &PACKAGE_VERSIONS,  &hidePackageVersions, "hide_package_versions", false, kInvert | kReloadMenu },
                { &CLEAN_VERSIONS,    &cleanVersionLabels,  "clean_version_labels",  false, kReloadMenu | kReloadMenu2 },
            };
            addHeader(list, VERSION_SETTINGS);
            addToggleRows(list, &ultrahandSection, kVersions);

            addHeader(list, LABEL_COLORS);
            addToggleRows(list, &ultrahandSection, kLabelColors);
        } else if (dropdownSelection == "glassMenu") {
            // Frosted Glass (only listed from 6 MB up)
            addHeader(list, FROSTED_GLASS);
            createToggleListItem(list, ENABLE, useFrostedGlass, "frosted_glass", false, false, false, false);

            const auto ultrahandSection = getKeyValuePairsFromSection(ULTRAHAND_CONFIG_INI_PATH, ULTRAHAND_PROJECT_NAME);
            s_glassUseBackgroundColor = iniBool(ultrahandSection, "glass_use_background_color", true);
            for (u32 c = 0; c < 3; ++c) {
                const auto it = ultrahandSection.find(kGlassBars[c + 2].key);
                s_glassColor[c] = (it != ultrahandSection.end() && !it->second.empty())
                    ? static_cast<u8>(std::clamp(ult::stoi(it->second), 0, 15)) : 0;
            }

            // On: the glass takes the theme's background color. Off: Red, Green and Blue.
            auto* useBackground = new tsl::elm::ToggleListItem(USE_BACKGROUND_COLOR, s_glassUseBackgroundColor, ON, OFF);
            useBackground->setStateChangedListener([this](bool state) {
                s_glassUseBackgroundColor = state;
                ult::glassRed   = state ? 0xFF : s_glassColor[0];
                ult::glassGreen = state ? 0xFF : s_glassColor[1];
                ult::glassBlue  = state ? 0xFF : s_glassColor[2];
                showGlassColorBars(!state);
                setUltrahandConfig("glass_use_background_color", state ? TRUE_STR : FALSE_STR);
            });
            list->addItem(useBackground);

            // Changes show live while sliding. config.ini is only written once the slider is
            // released. Y resets the selected trackbar (see handleInput).
            addHeader(list, PRESETS + " " + DIVIDER_SYMBOL + " \uE0E3 " + RESET);
            m_glassList = list;
            addGlassBar(0);
            addGlassBar(1);
            showGlassColorBars(!s_glassUseBackgroundColor);
        }

        // Two-page menus: the footer offers the other page (left page: "Settings ▷",
        // right page: "◁ Theme"); handleInput switches.
        bool onLeftPage = false;
        const char* const partner = pagePartner(dropdownSelection, &onLeftPage);
        std::string pageLeftLabel, pageRightLabel;
        if (partner != nullptr) {
            if (onLeftPage) pageRightLabel = (dropdownSelection == "wallpaperMenu") ? PRESETS :
                                             (dropdownSelection == "systemMenu")    ? TOOLS : SETTINGS;
            else            pageLeftLabel  = (dropdownSelection == "wallpaperSettingsMenu") ? WALLPAPER :
                                             (dropdownSelection == "toolsMenu")             ? SYSTEM : THEME;
        }
        auto* rootFrame = new tsl::elm::OverlayFrame(CAPITAL_ULTRAHAND_PROJECT_NAME, versionLabel, false, "", "",
                                                     pageLeftLabel, pageRightLabel);
        const std::string& pageCursor = onLeftPage ? s_themePageCursors.first : s_themePageCursors.second;
        if (partner != nullptr && (!onLeftPage || !pageCursor.empty())) {
            // Page switch: back to where the cursor was on this page (the left page jumps
            // to the checkmark on first entry). The root menu's "jump to Theme"
            // (themeWasChanged) stays pending for later.
            jumpItemName = pageCursor;
            jumpItemValue.clear();
            jumpItemExactMatch.store(true, release);
            tsl::elm::setJumpOffsetHint(pageCursor, onLeftPage ? s_themePageOffsets.first : s_themePageOffsets.second,
                                        onLeftPage ? s_themePageIndices.first : s_themePageIndices.second);
        } else if (dropdownSelection == "languageMenu" && !m_langCheckedLabel.empty()) {
            // Jump to the checked language by name (restores the scroll position after a change)
            jumpItemName = m_langCheckedLabel;
            jumpItemValue.clear();
            jumpItemExactMatch.store(true, release);
        } else if (inSubSettingsMenu && ((dropdownSelection == "languageMenu") || (dropdownSelection == KEY_COMBO_STR) ||
            (dropdownSelection == "themeMenu") || (dropdownSelection == "soundsMenu") || (dropdownSelection == "wallpaperMenu"))) {
            {
                jumpItemName.clear();
                jumpItemValue = CHECKMARK_SYMBOL;
                jumpItemExactMatch.store(false, release);
            }
        } else {
            if (languageWasChanged.exchange(false, std::memory_order_acq_rel)) {
                {
                    jumpItemName = LANGUAGE;
                    jumpItemValue.clear();
                    jumpItemExactMatch.store(true, release);
                }
            } else if (themeWasChanged) {
                {
                    jumpItemName = THEME;
                    jumpItemValue.clear();
                    jumpItemExactMatch.store(true, release);
                }
                themeWasChanged = false;
            } else {
                {
                    jumpItemName.clear();
                    jumpItemValue.clear();
                    jumpItemExactMatch.store(true, release);
                }
            }
        }
        if (!m_wallJumpText.empty()) list->jumpToItem(m_wallJumpText, m_wallJumpValue, true);   // wallpaper list
        else list->jumpToItem(jumpItemName, jumpItemValue, jumpItemExactMatch.load(acquire));

        rootFrame->setContent(list);
        return rootFrame;

    }

    virtual bool handleInput(u64 keysDown, u64 keysHeld, touchPosition touchInput, JoystickPosition leftJoyStick, JoystickPosition rightJoyStick) override {
        
        serviceResultFooterRestore(this);

        // Handle delete item continuous hold behavior
        if (isHolding) {
            // Exit Overlay System plays its own exit sound
            processHold(keysDown, keysHeld, holdStartTick, isHolding, [this]() { runHoldAction(); },
                        nullptr, true, m_holdAction != kHoldExitOverlaySystem);
        }

        const bool isRunningInterp = runningInterpreter.load(acquire);
        
        if (isRunningInterp) {
            return handleRunningInterpreter(keysDown, keysHeld);
        }
        
        if (lastRunningInterpreter.exchange(false, std::memory_order_acq_rel)) {
            markCommandResult();

            closeInterpreterThread();
            resetPercentages();

            interpreterDoneFeedback();

            return true;
        }
        
        if (handleGoBackAfter()) return true;

        // Recovery guard: if both navigation flags went false while this GUI is on top
        // (can happen after a hide/show cycle that interrupted a transition, or after a
        // rapid back-press chain left stale global state), re-derive them from this
        // instance's own identity.  This is a no-op on every normal path where createUI
        // correctly initialised the flags.
        if (!inSettingsMenu && !inSubSettingsMenu && !returningToSettings) {
            inSettingsMenu    = dropdownSelection.empty();
            inSubSettingsMenu = !dropdownSelection.empty();
        }

        if (inSettingsMenu && !inSubSettingsMenu) {
            if (!returningToSettings) {
                const bool logoTap = simulatedMenu.load(acquire);
                resetSimulatedInputs();
                if (useHomeShortcut && homeShortcut(keysDown, keysHeld, logoTap)) return true;
                
                const bool isTouching = stillTouching.load(acquire);
                const bool backKeyPressed = !isTouching && (((keysDown & KEY_B) && !(keysHeld & ~KEY_B & ALL_KEYS_MASK)));
                
                if (backKeyPressed) {

                    allowSlide.exchange(false, std::memory_order_acq_rel);
                    unlockedSlide.exchange(false, std::memory_order_acq_rel);
                    inSettingsMenu = false;
                    returningToMain = (lastMenu != "hiddenMenuMode");
                    returningToHiddenMain = !returningToMain;
                    lastMenu = "settingsMenu";
                    
                    if (reloadMenu) {
                        tsl::swapTo<MainMenu>(SwapDepth(3), lastMenuMode);
                        reloadMenu = false;
                    } else {
                        tsl::goBack();
                    }
                    return true;
                }
            } else {
                returningToSettings = false;
            }
        } else if (inSubSettingsMenu) {
            // Frosted Glass: Y resets the focused trackbar to its default (applied and saved at once).
            if (m_glassBars[0] && (keysDown & KEY_Y) && !(keysHeld & ~KEY_Y & ALL_KEYS_MASK) &&
                !stillTouching.load(acquire)) {
                const tsl::elm::Element* const focused = this->getFocusedElement();
                for (u32 i = 0; i < 5; ++i) {
                    if (!m_glassBars[i] || m_glassBars[i] != focused) continue;
                    const GlassBar& g = kGlassBars[i];
                    setGlassValue(i, static_cast<u8>(g.def));
                    setUltrahandConfig(g.key, ult::to_string(g.def));
                    m_glassBars[i]->setValueAndIndex(g.def);
                    m_glassBars[i]->triggerClickAnimation();
                    triggerEnterFeedback();
                    return true;
                }
            }
            // Wallpaper adjustments: Y resets the focused trackbar to 0 (drawn and saved at once).
            if (s_wallBarsOwner == this && (keysDown & KEY_Y) && !(keysHeld & ~KEY_Y & ALL_KEYS_MASK) &&
                !stillTouching.load(acquire)) {
                const tsl::elm::Element* const focused = this->getFocusedElement();
                if (s_wallAlphaBar && s_wallAlphaBar == focused) {   // Transparency: back to the default
                    s_wallAlphaBar->setValueAndIndex(15 - ult::kDefaultWallpaperAlpha);
                    ult::wallpaperAlpha.store(ult::kDefaultWallpaperAlpha, std::memory_order_relaxed);
                    saveWallpaperAlpha(ult::kDefaultWallpaperAlpha);
                    s_wallAlphaBar->triggerClickAnimation();
                    triggerEnterFeedback();
                    return true;
                }
                for (u32 i = 0; i < ult::WA_COUNT; ++i) {
                    if (!s_wallBars[i] || s_wallBars[i] != focused) continue;
                    s_wallBars[i]->setValueAndIndex(0);
                    if (ult::wallpaperAdjust[i].load(std::memory_order_relaxed) != 0) ult::beginWallpaperAdjustEdit();
                    ult::wallpaperAdjust[i].store(0, std::memory_order_relaxed);
                    saveWallpaperAdjust(i, 0);
                    s_wallBars[i]->triggerClickAnimation();
                    triggerEnterFeedback();
                    return true;
                }
            }
            // Wallpaper list: Y shows the next filter (All -> Videos -> Images); the cursor stays
            // on the hovered item if the new list has it, else goes to the selected one (see the list).
            if (!m_wallItems.empty() && (keysDown & KEY_Y) && !(keysHeld & ~KEY_Y & ALL_KEYS_MASK) &&
                !stillTouching.load(acquire)) {
                rememberWallpaperCursor();
                s_wallFilter = static_cast<u8>((wallpaperFilter() + 1) % 3);
                static const char* const kFilterKeys[3] = { "all", "videos", "images" };
                setUltrahandConfig("wallpaper_filter", kFilterKeys[s_wallFilter]);
                lastSelectedListItem = nullptr;    // points into this page, which swapTo deletes
                tsl::swapTo<UltrahandSettingsMenu>(dropdownSelection);
                triggerMoveFeedback();
                return true;
            }
            bool onLeftPage = false;
            if (const char* const partner = pagePartner(dropdownSelection, &onLeftPage)) {
                const u64 navKey = onLeftPage ? KEY_RIGHT : KEY_LEFT;
                const bool tapped = simulatedNextPage.exchange(false, std::memory_order_acq_rel);   // footer button
                // On a trackbar, LEFT/RIGHT switch pages only while it isn't sliding, or with R
                // held, as on package pages.
                const bool onTrack = onTrackBar.load(acquire);
                const bool pageKeyFree = !onTrack || (keysHeld & KEY_R) ||
                                         (!allowSlide.load(acquire) && !unlockedSlide.load(acquire));
                const u64 otherKeys = keysHeld & ~navKey & (onTrack ? ~static_cast<u64>(KEY_R) : ~0ULL) & ALL_KEYS_MASK;
                if (tapped || (!stillTouching.load(acquire) && pageKeyFree && (keysDown & navKey) && !otherKeys)) {
                    allowSlide.store(false, release);
                    unlockedSlide.store(false, release);
                    (onLeftPage ? s_themePageCursors.first : s_themePageCursors.second) = s_lastFocusedItemText;
                    (onLeftPage ? s_themePageOffsets.first : s_themePageOffsets.second) = tsl::elm::s_lastListOffset;
                    (onLeftPage ? s_themePageIndices.first : s_themePageIndices.second) = tsl::elm::s_lastListFocusIndex;
                    rememberWallpaperCursor();         // (wallpaper list only)
                    lastSelectedListItem = nullptr;    // points into this page, which swapTo deletes
                    tsl::swapTo<UltrahandSettingsMenu>(std::string(partner));
                    triggerNavigationFeedback();
                    return true;
                }
            }
            resetSimulatedInputs();
            
            const bool isTouching = stillTouching.load(acquire);
            const bool backKeyPressed = !isTouching && (((keysDown & KEY_B) && !(keysHeld & ~KEY_B & ALL_KEYS_MASK)));
            
            if (backKeyPressed) {
                if (exitOnBack) {
                    ult::launchingOverlay.store(true, std::memory_order_release);
                    tsl::Overlay::get()->close();
                    return true;
                }

                if (softwareHasUpdated) {
                    // Instead of going back, trigger the reload directly
                    setUltrahandConfig(IN_OVERLAY_STR, TRUE_STR);

                    ult::launchingOverlay.store(true, std::memory_order_release);
                    tsl::setNextOverlay(OVERLAY_PATH+"ovlmenu.ovl", "--skipCombo --comboReturn");
                    tsl::Overlay::get()->close();
                    return true;
                }

                allowSlide.exchange(false, std::memory_order_acq_rel);
                unlockedSlide.exchange(false, std::memory_order_acq_rel);
                inSubSettingsMenu = false;
                returningToSettings = true;
                s_themePageCursors = {};   // leaving the pages: forget their cursors
                s_themePageOffsets = {-1.0f, -1.0f};
                s_themePageIndices = {SIZE_MAX, SIZE_MAX};
                s_wallJumpSet = false;
                setGlassAside(false);      // wallpaper pages: frosted glass back, if it was set aside
                
                if (reloadMenu2) {
                    tsl::swapTo<UltrahandSettingsMenu>(SwapDepth(1));
                    reloadMenu2 = false;
                } else {
                    tsl::goBack();
                }
                return true;
            }
        }
        
        if (returningToSettings && !(keysDown & KEY_B)) {
            returningToSettings = false;
            inSettingsMenu = true;
            tsl::impl::parseOverlaySettings();
        }
        
        if (triggerExit.exchange(false, std::memory_order_acq_rel)) {
            ult::launchingOverlay.store(true, std::memory_order_release);

            if (softwareHasUpdated && requestOverlayExit()) {
            } else {
                tsl::setNextOverlay(OVERLAY_PATH+"ovlmenu.ovl");
            }
            tsl::Overlay::get()->close(); // Close the overlay
        }
        
        return false;
    }
};



int settingsMenuPageDepth = 0;
std::string rootEntryName, rootEntryMode, rootTitle, rootVersion;

bool modeComboModified = false;

class SettingsMenu : public tsl::Gui {
private:
    std::string entryName, entryMode, title, version, dropdownSelection, settingsIniPath;
    
    bool requiresAMS110Handling = false;

    bool isInSection, inQuotes, isFromMainMenu;
    int MAX_PRIORITY = 25;

    std::string modeTitle;

    u64 holdStartTick;
    bool isHolding = false;
    bool deleteItemFocused = false;

public:
    // Scroll memory: one place per overlay or package settings page
    size_t pageKey() const override { return pageKeyOf(entryName, entryMode, dropdownSelection); }
    bool logoActive() const override { return false; }   // overlay / package settings and their dropdowns

    SettingsMenu(const std::string& name, const std::string& mode, const std::string& title = {}, const std::string& version = {}, const std::string& selection = {}, bool _requiresAMS110Handling = false)
        : entryName(name), entryMode(mode), title(title), version(version), dropdownSelection(selection), requiresAMS110Handling(_requiresAMS110Handling) {
            // Only store once
            if (settingsMenuPageDepth == 0) {
               rootEntryName = name;
               rootEntryMode = mode;
               rootTitle = title;
               rootVersion = version;
            }
            settingsMenuPageDepth++;
        }

    ~SettingsMenu() {
        if (settingsMenuPageDepth > 0) {
            settingsMenuPageDepth--;
        }
        lastSelectedListItem = nullptr;
    }

    void createAndAddToggleListItem(
        tsl::elm::List* list,
        const std::string& label,
        bool initialState,
        const std::string& iniKey,
        std::string currentValue,
        const std::string& settingsIniPath,
        const std::string& entryName,
        bool handleReload = false
    ) {
        if (currentValue.empty() && !initialState) currentValue = FALSE_STR;

        auto* toggleListItem = new tsl::elm::ToggleListItem(label, initialState, ON, OFF);
        toggleListItem->setState(currentValue != FALSE_STR);
        toggleListItem->setStateChangedListener([this, iniKey, listItem = toggleListItem, handleReload](bool state) {
            tsl::Overlay::get()->getCurrentGui()->requestFocus(listItem, tsl::FocusDirection::None);
            setIniFileValue(this->settingsIniPath, this->entryName, iniKey, state ? TRUE_STR : FALSE_STR);
            if (handleReload) {
                reloadMenu = state || (reloadMenu2 = !state);
            }
            if (iniKey == "force_support") {
                if (state && tsl::notification) {
                    tsl::notification->showNow(NOTIFY_HEADER+FORCED_SUPPORT_WARNING, 20);
                }
            }
        });
        list->addItem(toggleListItem);
    }

    void createAndAddListItem(
        tsl::elm::List* list,
        const std::string& iStr,
        const std::string& priorityValue,
        const std::string& settingsIniPath,
        const std::string& entryName,
        bool isMini = false
    ) {
        auto* listItem = new tsl::elm::ListItem(iStr, "", isMini);
        listItem->setRadioSelector();

        if (iStr == priorityValue) {
            listItem->setValue(CHECKMARK_SYMBOL);
            lastSelectedListItem = listItem;
        }

        listItem->setClickListener([settingsIniPath=settingsIniPath, entryName=entryName, iStr, priorityValue, listItem](uint64_t keys) {
            if (runningInterpreter.load(acquire)) return false;


            if ((keys & KEY_A && !(keys & ~KEY_A & ALL_KEYS_MASK))) {
                if (iStr != priorityValue) {
                    reloadMenu = true; // Modify the global variable
                } else {
                    reloadMenu = false;
                }
    
                setIniFileValue(settingsIniPath, entryName, PRIORITY_STR, iStr);
                if (lastSelectedListItem)
                    lastSelectedListItem->setValue("");
                if (selectedListItem)
                    selectedListItem->setValue(iStr);
                listItem->setValue(CHECKMARK_SYMBOL);
                lastSelectedListItem = listItem;
                //tsl::shiftItemFocus(listItem);
                if (lastSelectedListItem)
                    lastSelectedListItem->triggerClickAnimation();
            }
            return false;
        });

        list->addItem(listItem);
    }
    
    void addDeleteItem(tsl::elm::List* list, bool isOverlay) {

        addGap(list, 12);

        auto* deleteListItem = new tsl::elm::ListItem(isOverlay ? DELETE_OVERLAY : DELETE_PACKAGE);
        deleteListItem->setValue(HOLD_A_SYMBOL, true);
        
        deleteListItem->setClickListener([this, deleteListItem](uint64_t keys) -> bool {
            if (runningInterpreter.load(std::memory_order_acquire))
                return false;
    
            // Start holding when A key is first pressed
            if ((keys & KEY_A) && !(keys & ~KEY_A & ALL_KEYS_MASK)) {
                if (!isHolding) {
                    isHolding = true;
                    runningInterpreter.store(true, release);
                    lastSelectedListItemFooter = deleteListItem->getValue();
                    deleteListItem->setValue(INPROGRESS_SYMBOL);
                    lastSelectedListItem = deleteListItem;
                    holdStartTick = armGetSystemTick();
                    displayPercentage.store(1, std::memory_order_release);
                }
                return true;
            }
            
            return false;
        });
        deleteListItem->disableClickAnimation();
        
        list->addItem(deleteListItem);
    }
    
    // Helper lambdas and common setup
    virtual tsl::elm::Element* createUI() override {
        settingsIniPath = (entryMode == OVERLAY_STR) ? OVERLAYS_INI_FILEPATH : PACKAGES_INI_FILEPATH;
        const std::string header = title + (!version.empty() ? (" " + version) : "");
        inSettingsMenu = dropdownSelection.empty();
        inSubSettingsMenu = !dropdownSelection.empty();
        
        // Load settings INI once
        auto settingsData = getParsedDataFromIniFile(settingsIniPath);
        auto secIt = settingsData.find(entryName);
        
        // Optimized value getter
        auto getValue = [&](const std::string& key) -> std::string {
            if (secIt == settingsData.end()) return {};
            const auto it = secIt->second.find(key);   // (one lookup, not count + at)
            return it != secIt->second.end() ? it->second : std::string();
        };
        
        // Common click handler for navigation
        auto navClick = [](const std::string& name, const std::string& mode, 
                              const std::string& overlayName, const std::string& overlayVersion,
                              const std::string& selection, tsl::elm::ListItem* item) {
            return [=](uint64_t keys) -> bool {
                if (runningInterpreter.load(acquire)) return false;
                if ((keys & KEY_A && !(keys & ~KEY_A & ALL_KEYS_MASK))) {
                    inMainMenu.store(false, std::memory_order_release);
                    //tsl::shiftItemFocus(item);
                    tsl::changeTo<SettingsMenu>(name, mode, overlayName, overlayVersion, selection);
                    selectedListItem = item;
                    //if (lastSelectedListItem) lastSelectedListItem->triggerClickAnimation();
                    return true;
                }
                return false;
            };
        };
        
        auto* list = new tsl::elm::List();
    
        if (inSettingsMenu) {
            addHeader(list, SETTINGS + " "+DIVIDER_SYMBOL+" " + header);
    
            // Key Combo Item
            {
                const std::string currentCombo = getValue(KEY_COMBO_STR);
                std::string displayCombo = currentCombo.empty() ? OPTION_SYMBOL : currentCombo;
                if (!currentCombo.empty()) convertComboToUnicode(displayCombo);
                
                auto* item = new tsl::elm::ListItem(KEY_COMBO);
                item->setValue(displayCombo);
                item->setClickListener(navClick(entryName, entryMode, title, version, KEY_COMBO_STR, item));
                list->addItem(item);
            }
    
            // Hide Toggle
            createAndAddToggleListItem(list, (entryMode == OVERLAY_STR) ? HIDE_OVERLAY : HIDE_PACKAGE,
                false, HIDE_STR, getValue(HIDE_STR), settingsIniPath, entryName, true);
    
            // Sort Priority Item
            {
                auto* item = new tsl::elm::ListItem(SORT_PRIORITY);
                item->setValue(getValue(PRIORITY_STR));
                item->setClickListener(navClick(entryName, entryMode, title, version, PRIORITY_STR, item));
                list->addItem(item);
            }
    
            // Mode-specific items
            if (entryMode == OVERLAY_STR) {
                // Only offer the Launch Arguments toggle when the user has actually set
                // launch_args for this overlay. Same cleanup as at launch (quotes removed),
                // plus whitespace, so "" / '' / blank values count as not set.
                std::string launchArgs = getValue(LAUNCH_ARGS_STR);
                removeQuotes(launchArgs);
                trim(launchArgs);
                if (!launchArgs.empty())
                    createAndAddToggleListItem(list, LAUNCH_ARGUMENTS, false, USE_LAUNCH_ARGS_STR,
                        getValue(USE_LAUNCH_ARGS_STR), settingsIniPath, entryName);
    
                const std::vector<std::string> modeList = splitIniList(getValue("mode_args"));
                if (!modeList.empty()) {
                    auto* item = new tsl::elm::ListItem(LAUNCH_MODES);
                    item->setValue(DROPDOWN_SYMBOL);
                    item->setClickListener(navClick(entryName, entryMode, title, version, MODE_STR, item));
                    list->addItem(item);
                }
                //if (!hideForceSupport && requiresLNY2 && requiresAMS110Handling) {
                if (forceSupportAllowed && requiresLNY2 && requiresAMS110Handling) {
                    createAndAddToggleListItem(list, FORCE_AMS110_SUPPORT,
                        false, "force_support", getValue("force_support"), settingsIniPath, entryName, true);
                }
            } else if (entryMode == PACKAGE_STR) {
                auto* item = new tsl::elm::ListItem(OPTIONS);
                item->setValue(DROPDOWN_SYMBOL);
                item->setClickListener(navClick(entryName, entryMode, title, version, "options", item));
                list->addItem(item);
            }
    
            if (!hideDelete) addDeleteItem(list , (entryMode == OVERLAY_STR));
            
        } else if (dropdownSelection == MODE_STR) {
            const std::vector<std::string> modeList = splitIniList(getValue("mode_args"));
            std::vector<std::string> combos = splitIniList(getValue("mode_combos"));
            const std::vector<std::string> labelList = splitIniList(getValue("mode_labels"));
            
            if (!modeList.empty()) {

                auto* systemMemoryHeader = new tsl::elm::CategoryHeader(MODE);
                systemMemoryHeader->setValue(KEY_COMBO, tsl::headerTextColor);
                list->addItem(systemMemoryHeader);
                
                if (combos.size() < modeList.size()) combos.resize(modeList.size(), "");
                
                for (size_t i = 0; i < modeList.size(); ++i) {
                    const std::string& mode = modeList[i];
                    const std::string displayName = (i < labelList.size() && !labelList[i].empty()) ? labelList[i] : mode;
                    std::string comboDisplay = combos[i].empty() ? OPTION_SYMBOL : combos[i];
                    convertComboToUnicode(comboDisplay);
                    
                    auto* item = new tsl::elm::ListItem(displayName);
                    item->setValue(comboDisplay);
                    item->setClickListener([=, this](uint64_t keys) -> bool {
                        if (runningInterpreter.load(acquire)) return false;
                        if ((keys & KEY_A && !(keys & ~KEY_A & ALL_KEYS_MASK))) {
                            inMainMenu.store(false, std::memory_order_release);

                            //tsl::shiftItemFocus(item);
                            tsl::changeTo<SettingsMenu>(entryName, OVERLAY_STR, mode, "", "mode_combo_" + std::to_string(i));
                            selectedListItem = item;
                            //if (lastSelectedListItem) lastSelectedListItem->triggerClickAnimation();
                            return true;
                        }
                        return false;
                    });
                    list->addItem(item);
                }
            }
            
        } else if (dropdownSelection == "options") {
            addHeader(list, OPTIONS);   // (it was always English)
            createAndAddToggleListItem(list, QUICK_LAUNCH, false, USE_QUICK_LAUNCH_STR, getValue(USE_QUICK_LAUNCH_STR), settingsIniPath, entryName);
            createAndAddToggleListItem(list, BOOT_COMMANDS, true, USE_BOOT_PACKAGE_STR, getValue(USE_BOOT_PACKAGE_STR), settingsIniPath, entryName);
            createAndAddToggleListItem(list, EXIT_COMMANDS, true, USE_EXIT_PACKAGE_STR, getValue(USE_EXIT_PACKAGE_STR), settingsIniPath, entryName);
            createAndAddToggleListItem(list, ERROR_LOGGING, false, USE_LOGGING_STR, getValue(USE_LOGGING_STR), settingsIniPath, entryName);
            
        } else if (dropdownSelection == PRIORITY_STR) {
            addHeader(list, SORT_PRIORITY);
            const std::string priorityValue = getValue(PRIORITY_STR);
            for (int i = 0; i <= MAX_PRIORITY; ++i) {
                createAndAddListItem(list, ult::to_string(i), priorityValue, settingsIniPath, entryName, true);
            }
            
        } else if (dropdownSelection == KEY_COMBO_STR) {
            addHeader(list, KEY_COMBO);
            const std::string currentCombo = getValue(KEY_COMBO_STR);
            
            // Get global default combo
            std::string globalDefault = parseValueFromIniSection(ULTRAHAND_CONFIG_INI_PATH, ULTRAHAND_PROJECT_NAME, KEY_COMBO_STR);
            trim(globalDefault);
            
            // No combo option
            auto* _item = newComboItem(OPTION_SYMBOL, currentCombo.empty());
            {
                _item->setClickListener([=, this](uint64_t keys) -> bool {
                    if (runningInterpreter.load(acquire)) return false;
                    if ((keys & KEY_A && !(keys & ~KEY_A & ALL_KEYS_MASK))) {
                        setIniFileValue(settingsIniPath, entryName, KEY_COMBO_STR, "");
                        tsl::hlp::loadEntryKeyCombos();
                        reloadMenu2 = true;
                        updateSelectionUI(_item, OPTION_SYMBOL);
                        return true;
                    }
                    return false;
                });
                list->addItem(_item);
            }
    
            // Predefined combos
            std::string mapped;
            for (const auto& combo : defaultCombos) {
                if (combo == globalDefault) continue;
                
                mapped = combo;
                convertComboToUnicode(mapped);
                
                auto* item = newComboItem(mapped, combo == currentCombo);
                item->setClickListener([=, this](uint64_t keys) -> bool {
                    if (runningInterpreter.load(acquire)) return false;
                    if ((keys & KEY_A && !(keys & ~KEY_A & ALL_KEYS_MASK))) {
                        if (combo != currentCombo) {
                            removeKeyComboFromOthers(combo, entryName);
                            setIniFileValue(settingsIniPath, entryName, KEY_COMBO_STR, combo);
                            tsl::hlp::loadEntryKeyCombos();
                        }
                        reloadMenu2 = true;
                        if (_item) _item->setValue("");
                        updateSelectionUI(item, mapped);
                        return true;
                    }
                    return false;
                });
                list->addItem(item);
            }
            
        } else if (dropdownSelection.rfind("mode_combo_", 0) == 0) {
            const size_t idx = ult::stoi(dropdownSelection.substr(11)); // 11 = strlen("mode_combo_")
            
            const std::vector<std::string> labelList = splitIniList(getValue("mode_labels"));
            const std::string labelText = (idx < labelList.size() && !labelList[idx].empty()) ? 
                                   labelList[idx] : "'" + title + "'";
            modeTitle = (idx < labelList.size() && !labelList[idx].empty()) ? labelList[idx] : title;
            
            addHeader(list, KEY_COMBO + " "+DIVIDER_SYMBOL+" " + labelText);
    
            std::vector<std::string> comboList = splitIniList(getValue("mode_combos"));
            if (idx >= comboList.size()) comboList.resize(idx + 1, "");
            const std::string currentCombo = comboList[idx];
    
            // Get global default
            std::string globalDefault = parseValueFromIniSection(ULTRAHAND_CONFIG_INI_PATH, ULTRAHAND_PROJECT_NAME, KEY_COMBO_STR);
            trim(globalDefault);
    
            // No combo option
            auto* _item = newComboItem(OPTION_SYMBOL, currentCombo.empty());
            {
                _item->setClickListener([=, this](uint64_t keys) mutable -> bool {
                    if (runningInterpreter.load(acquire)) return false;
                    if ((keys & KEY_A && !(keys & ~KEY_A & ALL_KEYS_MASK))) {
                        auto combos = comboList; // copy for modification
                        combos[idx].clear();
                        const std::string newStr = "(" + joinIniList(combos) + ")";
                        removeKeyComboFromOthers(newStr, entryName);
                        setIniFileValue(settingsIniPath, entryName, "mode_combos", newStr);
                        tsl::hlp::loadEntryKeyCombos();
                        modeComboModified = true;
                        updateSelectionUI(_item, OPTION_SYMBOL);
                        return true;
                    }
                    return false;
                });
                list->addItem(_item);
            }
    
            // Valid combos
            std::string mapped;
            for (const auto& combo : defaultCombos) {
                if (combo == globalDefault) continue;
                
                mapped = combo;
                convertComboToUnicode(mapped);
                
                auto* item = newComboItem(mapped, combo == currentCombo);
                item->setClickListener([=, this](uint64_t keys) mutable -> bool {
                    if (runningInterpreter.load(acquire)) return false;
                    if ((keys & KEY_A && !(keys & ~KEY_A & ALL_KEYS_MASK))) {
                        if (combo != currentCombo) {   // (comboList[idx]: not captured, one copy less per item)
                            removeKeyComboFromOthers(combo, entryName);
                            const std::string comboStr = parseValueFromIniSection(settingsIniPath, entryName, "mode_combos");
                            auto combos = splitIniList(comboStr);
                            if (idx >= combos.size()) combos.resize(idx + 1, "");
                            combos[idx] = combo;
                            setIniFileValue(settingsIniPath, entryName, "mode_combos", "(" + joinIniList(combos) + ")");
                            tsl::hlp::loadEntryKeyCombos();
                        }
                        modeComboModified = true;
                        if (_item) _item->setValue("");
                        updateSelectionUI(item, mapped);
                        return true;
                    }
                    return false;
                });
                list->addItem(item);
            }
        } else {
            addBasicListItem(list, FAILED_TO_OPEN + ": " + settingsIniPath);
        }
    
        auto* rootFrame = new tsl::elm::OverlayFrame(CAPITAL_ULTRAHAND_PROJECT_NAME, versionLabel);
        
        if (inSubSettingsMenu && (dropdownSelection == KEY_COMBO_STR || dropdownSelection == PRIORITY_STR || 
                                 dropdownSelection.rfind("mode_combo_", 0) == 0)) {
            jumpItemName.clear();
            jumpItemValue = CHECKMARK_SYMBOL;
            jumpItemExactMatch.store(true, release);
        }
        
        list->jumpToItem(jumpItemName, jumpItemValue, jumpItemExactMatch.load(acquire));
        rootFrame->setContent(list);
        return rootFrame;
    }
    
    // A key combo option: a radio row, checked when it is the current combo
    tsl::elm::ListItem* newComboItem(const std::string& text, bool current) {
        auto* item = new tsl::elm::ListItem(text);
        item->setRadioSelector();
        if (current) {
            item->setValue(CHECKMARK_SYMBOL);
            lastSelectedListItem = item;
        }
        return item;
    }

    // Back to the main menu (the hidden one if it came from there), on this entry
    void swapBackToMain() {
        size_t popCount = 2;
        if (lastMenu == "hiddenMenuMode") {
            inMainMenu.store(false, std::memory_order_release);
            inHiddenMode.store(true, std::memory_order_release);
            if (entryMode == OVERLAY_STR) {
                setUltrahandConfig(IN_HIDDEN_OVERLAY_STR, TRUE_STR);
                popCount = 3;
            }
        }

        jumpItemName = rootTitle;
        jumpItemValue = rootVersion;
        jumpItemExactMatch.store(false, release);
        skipJumpReset.store(true, release);
        jumpItemFallbacks = std::move(settingsReturnFallbacks);
        settingsReturnFallbacks.clear();

        tsl::swapTo<MainMenu>(SwapDepth(popCount), lastMenuMode);
    }

    /**
     * @brief Handles user input for the configuration overlay.
     *
     * This function processes user input and responds accordingly within the configuration overlay.
     * It captures key presses and performs actions based on user interactions.
     *
     * @param keysDown   A bitset representing keys that are currently pressed.
     * @param keysHeld   A bitset representing keys that are held down.
     * @param touchInput Information about touchscreen input.
     * @param leftJoyStick Information about the left joystick input.
     * @param rightJoyStick Information about the right joystick input.
     * @return `true` if the input was handled within the overlay, `false` otherwise.
     */
    virtual bool handleInput(u64 keysDown, u64 keysHeld, touchPosition touchInput, JoystickPosition leftJoyStick, JoystickPosition rightJoyStick) override {

        if (handleGoBackAfter()) return true;

        static bool runAfter = false;
        if (runAfter) {
            runAfter = false;
            // Reset navigation state properly
            inSettingsMenu = false;
            inSubSettingsMenu = false;
            
            // Determine return destination
            if (lastMenu != "hiddenMenuMode")
                returningToMain = true;
            else
                returningToHiddenMain = true;
            
            runningInterpreter.store(false, release);
            swapBackToMain();
            return true;
        }

        // Handle delete item continuous hold behavior
        if (isHolding) {
            processHold(keysDown, keysHeld, holdStartTick, isHolding, [this]() {
                std::string targetPath;
                bool hasTarget = false;
        
                if (!entryName.empty() && entryMode == OVERLAY_STR) {
                    targetPath = OVERLAY_PATH + entryName;
                    hasTarget = true;
                } else if (!entryName.empty()) {
                    targetPath = PACKAGE_PATH + entryName + "/";
                    hasTarget = true;
                }
        
                if (hasTarget) {
                    deleteFileOrDirectory(targetPath);
                    removeIniSection(settingsIniPath, entryName);
                    fileInfoEpoch.fetch_add(1, std::memory_order_acq_rel);   // the lists read the folder afresh
        
                    if (lastSelectedListItem) {
                        lastSelectedListItem->setValue(CHECKMARK_SYMBOL);
                        lastSelectedListItem = nullptr;
                    }
                    
                    triggerMoveFeedback(true);
                    runAfter = true;
                } else if (lastSelectedListItem) {
                    lastSelectedListItem->setValue(CROSSMARK_SYMBOL);
                    lastSelectedListItem = nullptr;
                }
            }, nullptr, true); // false = do NOT reset storedCommands
        }

        // Recovery guard: if both navigation flags went false while this GUI is on top
        // (can happen after a hide/show cycle that interrupted a transition, or after a
        // rapid back-press chain left stale global state), re-derive them from this
        // instance's own identity.  This is a no-op on every normal path where createUI
        // correctly initialised the flags.
        if (!inSettingsMenu && !inSubSettingsMenu && !returningToSettings) {
            inSettingsMenu    = dropdownSelection.empty();
            inSubSettingsMenu = !dropdownSelection.empty();
        }

        if (inSettingsMenu && !inSubSettingsMenu) {
            if (!returningToSettings) {
                if (simulatedNextPage.load(acquire))
                    simulatedNextPage.store(false, release);
                if (simulatedMenu.load(acquire))
                    simulatedMenu.store(false, release);

                const bool isTouching = stillTouching.load(acquire);
                const bool backKeyPressed = !isTouching && (((keysDown & KEY_B) && !(keysHeld & ~KEY_B & ALL_KEYS_MASK)));
    
                // Note: Original code uses !stillTouching without .load() - preserving this exactly
                if (backKeyPressed) {
                    if (allowSlide.load(acquire))
                        allowSlide.store(false, release);
                    if (unlockedSlide.load(acquire))
                        unlockedSlide.store(false, release);
                    inSettingsMenu = false;
                    
                    // Determine return destination
                    if (lastMenu != "hiddenMenuMode")
                        returningToMain = true;
                    else
                        returningToHiddenMain = true;
                    
                    if (reloadMenu) {
                        reloadMenu = false;
                        
                        swapBackToMain();
                    } else {
                        tsl::goBack();
                    }
                    
                    lastMenu = "settingsMenu";
                    return true;
                }
            }
        } else if (inSubSettingsMenu) {
            resetSimulatedInputs();
            
            // Note: Original code uses stillTouching.load() here - preserving this difference
            const bool isTouching = stillTouching.load(acquire);
            const bool backKeyPressed = !isTouching && (((keysDown & KEY_B) && !(keysHeld & ~KEY_B & ALL_KEYS_MASK)));
            
            
            if (backKeyPressed) {
                allowSlide.exchange(false, std::memory_order_acq_rel);
                unlockedSlide.exchange(false, std::memory_order_acq_rel);
                

                if (dropdownSelection == MODE_STR) {
                    modeTitle = LAUNCH_MODES;
                    reloadMenu2 = true;
                }
                else if (dropdownSelection.rfind("mode_combo_", 0) != 0) {
                    inSubSettingsMenu = false;
                    returningToSettings = true;
                } else {
                    // mode_combo_ case: clear the sub-menu flag even though we are not
                    // setting returningToSettings. The swapTo/goBack block below handles
                    // routing; without this, inSubSettingsMenu stays true on the parent
                    // SettingsMenu when plain goBack() is used, causing a stale-flag
                    // double-pop on the next B press and a potential stuck state.
                    inSubSettingsMenu = false;
                }
    
                // Step 1: Go back one menu level
                // Step 2: If reload is needed, change to SettingsMenu with focus
                if (reloadMenu2 || modeComboModified) {
                    // A mode's combo changed (and nothing else): back to the modes list to show it
                    const bool toModes = !reloadMenu2;
                    reloadMenu2 = false;

                    // Provide jump target context (the mode that was just edited)
                    jumpItemName = modeTitle;
                    jumpItemValue.clear();
                    jumpItemExactMatch.store(true, release);

                    tsl::swapTo<SettingsMenu>(
                        SwapDepth(2),
                        rootEntryName,
                        rootEntryMode,
                        rootTitle,
                        rootVersion,
                        toModes ? MODE_STR : std::string()
                    );
                } else {
                    tsl::goBack();
                }

                if (modeComboModified) {
                    modeComboModified = false;
                }
    
                return true;
            }
        }
        
        if (returningToSettings && !(keysDown & KEY_B)) {
            returningToSettings = false;
            inSettingsMenu = true;
        }
    
        handleTriggerExit();
        
        return false;
    }
};


bool overrideTitle = false, overrideVersion = false;

class ScriptOverlay : public tsl::Gui {
private:
    std::vector<std::vector<std::string>> commands;
    std::string filePath, specificKey;
    bool isInSection = false, inQuotes = false, isFromMainMenu = false, isFromPackage = false, isFromSelectionMenu = false;
    bool tableMode = false;

    std::string lastPackageHeader;
    bool showWidget = false;

    void addListItem(tsl::elm::List* list, const std::string& line) {
        auto* listItem = new tsl::elm::ListItem(line);
        listItem->setKeepTag(true);
        listItem->setClickListener([filePath=filePath, specificKey=specificKey, listItem, line](uint64_t keys) {
            if (runningInterpreter.load(acquire)) return false;

            if ((keys & KEY_A && !(keys & ~KEY_A & ALL_KEYS_MASK))) {
                
                std::vector<std::vector<std::string>> commandVec;
                std::vector<std::string> commandParts;
                std::string currentPart;
                bool inQuotes = false;

                for (char ch : line) {
                    if (ch == '\'') {
                        inQuotes = !inQuotes;
                        if (!inQuotes) {
                            commandParts.emplace_back(std::move(currentPart));
                        }
                    } else if (ch == ' ' && !inQuotes) {
                        if (!currentPart.empty()) {
                            commandParts.emplace_back(std::move(currentPart));
                        }
                    } else {
                        currentPart += ch;
                    }
                }
                if (!currentPart.empty()) {
                    commandParts.emplace_back(std::move(currentPart));
                }

                commandVec.emplace_back(std::move(commandParts));

                executeInterpreterCommands(std::move(commandVec), filePath, specificKey);
                listItem->disableClickAnimation();
                listItem->setValue(INPROGRESS_SYMBOL);

                lastSelectedListItem = listItem;
               
                lastRunningInterpreter.store(true, std::memory_order_release);
                listItem->triggerClickAnimation();
                return true;
            }
            return false;
        });
        list->addItem(listItem);
    }

#if !defined(__SWITCH2__)   // (no hekate on Switch 2)
    // Under a "reboot boot / ini <entry>" script: that hekate entry as it is in its ini, with the
    // file's name as the header. The entry is found the way the reboot command finds it; nothing
    // is added if it isn't there.
    void addRebootEntry(tsl::elm::List* list, bool isIni, std::string option) {
        removeQuotes(option);
        const Payload::HekateConfigList configs = isIni ? Payload::LoadIniConfigList() : Payload::LoadHekateConfigList();
        const Payload::HekateConfig* config = findHekateConfig(configs, option);
        if (!config) return;

        const std::string path = isIni ? "sdmc:/bootloader/ini/" + config->file : config->file;
        const std::string entryHeader = "[" + config->name + "]";

        // The entry's lines, from its [name] to the next section
        std::vector<std::string> sectionLines;
        bool inEntry = false;
        for (std::string& line : readListFromFile(path)) {
            trim(line);
            if (line.empty()) continue;
            if (line.front() == '[') {
                if (inEntry) break;
                inEntry = (line == entryHeader);
            }
            if (inEntry) sectionLines.push_back(std::move(line));
        }
        if (!sectionLines.empty())
            addLinesTable(list, getNameFromPath(path), sectionLines);
    }
#endif

    // A header and its lines as a table (wrapped by character, indented), as table mode shows a
    // script. gapFirst: a gap row between the header and the table.
    void addLinesTable(tsl::elm::List* list, const std::string& header, std::vector<std::string>& lines, bool gapFirst = false) {
        const std::vector<std::vector<std::string>> noTableData;
        std::vector<std::string> infoLines(lines.size());
        addHeader(list, header);
        if (gapFirst) addDummyListItem(list);
        drawTable(list, noTableData, lines, infoLines, 163, 20, 9+2, 4,
                  DEFAULT_STR, DEFAULT_STR, DEFAULT_STR, LEFT_STR, false, false, false, true, "char", true);
    }

public:
    bool logoActive() const override { return false; }
    ScriptOverlay(std::vector<std::vector<std::string>>&& cmds, const std::string& file, const std::string& key = {},
        const std::string& fromMenu = {}, bool tableMode = false, const std::string& _lastPackageHeader = {}, bool showWidget = false)
        : commands(cmds), filePath(file), specificKey(key), tableMode(tableMode), lastPackageHeader(_lastPackageHeader), showWidget(showWidget) {

            isFromMainMenu = (fromMenu == "main");
            isFromPackage = (fromMenu == "package");
            isFromSelectionMenu = (fromMenu == "selection");
        }

    ~ScriptOverlay() {}

    virtual tsl::elm::Element* createUI() override {
        inScriptMenu = true;
        loadRootTranslationsFor(filePath);
        std::string packageName = getNameFromPath(filePath);
        if (packageName == ".packages") packageName = ROOT_PACKAGE;
        else if (!packageRootLayerTitle.empty()) packageName = packageRootLayerTitle;
        auto* list = new tsl::elm::List();
        
        
        bool noClickableItems = false;

    #if !defined(__SWITCH2__)
        // The first "reboot boot / ini <entry>": its entry is shown below the commands
        int rebootKind = 0;   // 1: boot, 2: ini
        std::string rebootEntry;
        for (const auto& command : commands) {
            if (command.size() >= 3 && command[0] == "reboot" && (command[1] == "boot" || command[1] == "ini")) {
                rebootKind = (command[1] == "ini") ? 2 : 1;
                rebootEntry = command[2];
                break;
            }
        }
    #endif

        if (!tableMode) {
            size_t index = 0, tryCount = 0;
            std::string combinedCommand;
            // If not in table mode, loop through commands and display each command as a list item
            for (auto& command : commands) {
                if (index == 0 && command[0] != "try:" && command[0] != "on:" && command[0] != "off:") {
                    addHeader(list, specificKey);
                }
                if (command[0] == "try:") {
                    tryCount++;
                    index++;
                    addHeader(list, specificKey+" "+DIVIDER_SYMBOL+" "+"Try"+" #"+ult::to_string(tryCount));
                    continue;
                }
                if (command[0] == "on:") {
                    index++;
                    addHeader(list, specificKey+" "+DIVIDER_SYMBOL+" "+ON);
                    continue;
                }
                if (command[0] == "off:") {
                    index++;
                    addHeader(list, specificKey+" "+DIVIDER_SYMBOL+" "+OFF);
                    continue;
                }
                combinedCommand = joinCommands(command); // Join commands into a single line for display
                addListItem(list, combinedCommand);
                index++;
                command = {};
            }
        } else {

            noClickableItems = true;

            // Table mode: each command is a line of the table
            std::vector<std::string> sectionLines;
            std::string packageSourcePath;

            for (auto& command : commands) {
                if (command.size() > 1 && command[0] == "package_source") {
                    packageSourcePath = command[1];
                    preprocessPath(packageSourcePath, filePath);
                }
                sectionLines.push_back(joinCommands(command));
                command = {};
            }

            addLinesTable(list, specificKey, sectionLines, true);

            // The package source's lines under it, with the file's name as the header
            if (!packageSourcePath.empty()) {
                sectionLines = readListFromFile(packageSourcePath, 0, true);
                addLinesTable(list, getNameFromPath(packageSourcePath), sectionLines);
            }
        }

    #if !defined(__SWITCH2__)
        if (rebootKind)
            addRebootEntry(list, rebootKind == 2, std::move(rebootEntry));
    #endif

        const std::string packageVersion = isFromMainMenu ? "" : packageRootLayerVersion;


        // The root package's (its pages' too): Ultrahand's logo and widget at the top, as on its
        // own pages (SelectionOverlay does the same)
        auto* rootFrame = (filePath == PACKAGE_PATH)
            ? new tsl::elm::OverlayFrame(CAPITAL_ULTRAHAND_PROJECT_NAME, versionLabel, noClickableItems)
            : new tsl::elm::OverlayFrame(packageName,
                !lastPackageHeader.empty() ? tsl::stripTextTags(lastPackageHeader) + "?Ultrahand Script" : (packageVersion.empty() ? CAPITAL_ULTRAHAND_PROJECT_NAME + " Script" : packageVersion + " "+DIVIDER_SYMBOL+" " + CAPITAL_ULTRAHAND_PROJECT_NAME + " Script"),
                noClickableItems);

        rootFrame->setContent(list);
        if (showWidget)
            rootFrame->m_showWidget = true;

        triggerSettingsFeedback();
        return rootFrame;
    }

    virtual bool handleInput(u64 keysDown, u64 keysHeld, touchPosition touchInput, JoystickPosition leftJoyStick, JoystickPosition rightJoyStick) override {
        
        const bool isRunningInterp = runningInterpreter.load(acquire);
        

        if (isRunningInterp) return handleRunningInterpreter(keysDown, keysHeld);
        
        if (lastRunningInterpreter.exchange(false, std::memory_order_acq_rel)) {
            markCommandResult();
            closeInterpreterThread();

            interpreterDoneFeedback();
            return true;
        }
        
        if (handleGoBackAfter()) return true;
        
        if (inScriptMenu) {
            resetSimulatedInputs();
            
            
            const bool isTouching = stillTouching.load(acquire);
            const bool backKeyPressed = !isTouching && (((keysDown & KEY_B) && !(keysHeld & ~KEY_B & ALL_KEYS_MASK)));
            
            if (backKeyPressed) {
                if (allowSlide.load(acquire))
                    allowSlide.store(false, release);
                if (unlockedSlide.load(acquire))
                    unlockedSlide.store(false, release);
                inScriptMenu = false;
                
                // Handle return destination logic
                if (isFromPackage) {
                    returningToPackage = lastMenu == "packageMenu";
                    returningToSubPackage = lastMenu == "subPackageMenu";
                }
                else if (isFromSelectionMenu) {
                    returningToSelectionMenu = isFromSelectionMenu;
                }
                else if (isFromMainMenu) {
                    returningToMain = isFromMainMenu;
                }
                
                tsl::goBack();
                return true;
            }
        }
        
        handleTriggerExit();
        if (handleTriggerReturnToPackages(filePath)) return true;
        
        return false;
    }

private:
    // A command's parts as one line, with the quotes a part needs (as it would be written)
    std::string joinCommands(const std::vector<std::string>& commandParts) {
        std::string combinedCommand;

        // A section header (e.g. "[*Boot Entry]" or "[hekate]"): the parts as they are
        const bool isHeader = !commandParts.empty() && commandParts.front().front() == '[' && commandParts.back().back() == ']';

        for (const auto& part : commandParts) {
            if (isHeader) {
                combinedCommand += part;
            } else if (part.empty()) {
                combinedCommand += "''";   // empty quotes are kept
            } else if ((part.front() == '"' && part.back() == '"') || (part.front() == '\'' && part.back() == '\'') ||
                       part.find(' ') == std::string::npos) {
                combinedCommand += part;   // already quoted, or no spaces
            } else {
                // Spaces: in double quotes if it contains a single quote, else in single quotes
                const char quote = (part.find('\'') != std::string::npos) ? '"' : '\'';
                combinedCommand += quote;
                combinedCommand += part;
                combinedCommand += quote;
            }
            combinedCommand += ' ';
        }

        if (!combinedCommand.empty()) combinedCommand.pop_back();   // the trailing space
        return combinedCommand;
    }


};


// Set to globals for reduced lambda overhead

struct ReturnContext {
    std::string packagePath;
    std::string sectionName;
    std::string currentPage;
    std::string packageName;
    std::string pageHeader;
    std::string option;
    size_t nestedLayer = 0;

    void clear() {
        packagePath.clear();
        sectionName.clear();
        currentPage.clear();
        packageName.clear();
        pageHeader.clear();
        option.clear();
        nestedLayer = 0;
    }
};

static std::stack<ReturnContext> returnContextStack;

// Where to come back to from a page opened off a package item
[[gnu::noinline]] static void pushReturnContext(const std::string& packagePath, const std::string& sectionName,
                                                const std::string& currentPage, const std::string& packageName,
                                                const std::string& pageHeader, const std::string& option, size_t nestedLayer) {
    returnContextStack.push({ .packagePath = packagePath, .sectionName = sectionName, .currentPage = currentPage,
                              .packageName = packageName, .pageHeader = pageHeader, .option = option,
                              .nestedLayer = nestedLayer });
}

// ----------------------------------------------------------------------------------------
// "open" command return-context persistence
//
// The "open" package command launches an external overlay by exiting this process (see
// utils.hpp's "open" branch + tesla.hpp's overlayLaunchRequested consumer), so anything we
// want to survive until that overlay closes and ovlmenu.ovl relaunches has to go to disk.
//
// captureOpenReturnContext() is invoked synchronously, on the interpreter thread, from
// utils.hpp right as "open" fires. It runs while PackageMenu's own handleInput() is gated
// off by runningInterpreter, so touching returnContextStack / navigation globals here is
// safe under the same implicit convention the rest of the navigation code already relies on.
//
// loadOpenReturnContext() is consumed once, in Overlay::loadInitialGui(), on the next boot.
// It is single-use: the file is deleted as soon as it's read, regardless of outcome, so a
// malformed or stale file can never cause more than one incorrect restore attempt.
//
// Any launch-combo-driven overlay switch (handled generically in tesla.hpp, applies to any
// overlay, not just this one) deletes the file outright — a combo always abandons the
// return context, only a plain back-out restores it.
// ----------------------------------------------------------------------------------------

// "open" from an item of a selection list (e.g. a list of games): the item, and once back, the
// package item whose click opens the list again (see PackageMenu::update)
static std::string reopenSelectionItem;
static tsl::elm::ListItem* reopenSelectionListItem = nullptr;

static void captureOpenReturnContext() {
    // In a selection list: its page is on top of the stack (pushed as the list opened). The root
    // package's is left out, as its own items are.
    const bool inPackage   = inPackageMenu || inSubPackageMenu;
    const bool inSelection = !inPackage && inSelectionMenu && !returnContextStack.empty() &&
                             returnContextStack.top().packagePath != PACKAGE_PATH;
    if (!inPackage && !inSelection) {
        // "open" fired outside an interactive package menu (e.g. from boot_package.ini or
        // exit_package.ini) — there's nothing meaningful to return to. Make sure no stale
        // file from an earlier session can be picked up later.
        if (isFile(OPEN_RETURN_CONTEXT_FILEPATH))
            deleteFileOrDirectory(OPEN_RETURN_CONTEXT_FILEPATH);
        return;
    }

    // Drain the existing ancestor stack (oldest-first once reversed). Safe to destroy it —
    // this process is about to exit once the overlay launch fires.
    std::vector<ReturnContext> frames;
    frames.reserve(returnContextStack.size() + 1);
    while (!returnContextStack.empty()) {
        frames.push_back(returnContextStack.top());
        returnContextStack.pop();
    }
    for (size_t i = 0, j = frames.size(); i < j / 2; ++i)
        std::swap(frames[i], frames[j - 1 - i]);

    // Append the leaf: exactly where we are right now (a selection list's page is there already).
    if (!inSelection) {
        ReturnContext leaf;
        leaf.packagePath = lastOpenPackagePath;
        leaf.sectionName = lastOpenDropdownSection;
        leaf.currentPage = lastOpenCurrentPage;
        leaf.packageName = lastOpenPackageName;
        leaf.pageHeader  = lastOpenPageHeader;
        leaf.option      = s_lastFocusedItemText;
        leaf.nestedLayer = lastOpenNestedLayer;
        frames.push_back(std::move(leaf));
    }

    FILE* file = fopen(OPEN_RETURN_CONTEXT_FILEPATH.c_str(), "w");
    if (!file)
        return;
    // fputs + snprintf: same output as fprintf, without pulling in the FILE printf engine
    const auto putCount = [file](size_t n) {
        char num[24];
        snprintf(num, sizeof(num), "%zu", n);
        fputLine(file, num);
    };
    putCount(frames.size());
    for (const auto& f : frames) {
        fputLine(file, f.packagePath); fputLine(file, f.sectionName); fputLine(file, f.currentPage);
        fputLine(file, f.packageName); fputLine(file, f.pageHeader);  fputLine(file, f.option);
        putCount(f.nestedLayer);
    }
    // Left/right page cursor memory (pkgPageCursors), indexed by nesting level exactly as it
    // is at runtime. Without this, restoring the leaf via initially<PackageMenu>() lands on
    // the correct page and item, but swiping to the *other* page afterward would show a blank
    // cursor instead of wherever the user actually left it — this block is what carries that
    // memory across the "open" round-trip the same way returnContextStack already does for
    // the package/section/item position itself.
    putCount(pkgPageCursors.size());
    for (const auto& cursor : pkgPageCursors) {
        fputLine(file, cursor.first); fputLine(file, cursor.second);
    }
    // MainMenu's own left/right tab cursor memory (mainMenuLeftItem/mainMenuRightItem).
    // "open" causes a genuine process exit — these are plain process-lifetime globals, so
    // without carrying them across the round-trip the same way pkgPageCursors is just above,
    // they'd silently reset to "" the moment the new process boots. That's invisible until
    // the user backs all the way out to MainMenu and swipes to the *other* tab from the one
    // this restore lands on: instead of recalling wherever they actually left that tab (e.g.
    // "Tetris" on Overlays), it would land on the first item, indistinguishable from the tab
    // never having been visited at all.
    fputLine(file, mainMenuLeftItem); fputLine(file, mainMenuRightItem);
    if (inSelection) fputLine(file, s_lastFocusedItemText);   // the list's item
    fclose(file);
}

struct OpenReturnContextData {
    std::vector<ReturnContext> ancestors; // push onto returnContextStack, oldest-first
    ReturnContext leaf;                   // where to land
    std::vector<std::pair<std::string,std::string>> pageCursors; // restore into pkgPageCursors, indexed by nesting level
    std::string mainMenuLeftItem;  // restore into the global of the same name (MainMenu tab memory)
    std::string mainMenuRightItem; // restore into the global of the same name (MainMenu tab memory)
    std::string selectionItem;     // the leaf's option is a selection list: open it on this item
};

// Reads and deletes OPEN_RETURN_CONTEXT_FILEPATH (single-use, regardless of outcome).
// Returns false if there's nothing to restore or the file is malformed/stale.
static bool loadOpenReturnContext(OpenReturnContextData& out) {
    if (!isFile(OPEN_RETURN_CONTEXT_FILEPATH))
        return false;

    FILE* file = fopen(OPEN_RETURN_CONTEXT_FILEPATH.c_str(), "r");
    if (!file) {
        // Couldn't open it (permissions, race, whatever) — still try to remove it so a
        // persistently-unreadable file can't wedge every future boot into this same dead end.
        deleteFileOrDirectory(OPEN_RETURN_CONTEXT_FILEPATH);
        return false;
    }

    static constexpr size_t BUFFER_SIZE = 1024;
    char buffer[BUFFER_SIZE];

    // Reads one line into 'dest', stripping a trailing \n and \r\n. Returns false at EOF/error.
    auto readLine = [&](std::string& dest) -> bool {
        if (!fgets(buffer, BUFFER_SIZE, file))
            return false;
        size_t len = strlen(buffer);
        if (len > 0 && buffer[len - 1] == '\n') {
            buffer[--len] = '\0';
            if (len > 0 && buffer[len - 1] == '\r')
                buffer[len - 1] = '\0';
        }
        dest.assign(buffer);
        return true;
    };

    bool ok = true;
    std::vector<ReturnContext> frames;

    std::string countLine;
    if (!readLine(countLine)) {
        ok = false;
    }

    size_t count = 0;
    if (ok) {
        count = static_cast<size_t>(std::strtoul(countLine.c_str(), nullptr, 10));
        if (count == 0 || count > 64) // sanity guard against a corrupt file
            ok = false;
    }

    if (ok) {
        frames.reserve(count);
        for (size_t i = 0; i < count; ++i) {
            ReturnContext f;
            std::string nestedLayerStr;
            if (!readLine(f.packagePath) || !readLine(f.sectionName) ||
                !readLine(f.currentPage)  || !readLine(f.packageName) ||
                !readLine(f.pageHeader)   || !readLine(f.option) ||
                !readLine(nestedLayerStr)) {
                ok = false;
                break;
            }
            f.nestedLayer = static_cast<size_t>(std::strtoul(nestedLayerStr.c_str(), nullptr, 10));
            frames.push_back(std::move(f));
        }
    }

    // Left/right page cursor memory (pkgPageCursors block). Optional in the sense that a
    // parse failure here only loses page-cursor memory, not the leaf/ancestor restore itself —
    // 'ok' from the frames parse above is what still gates the overall restore.
    std::vector<std::pair<std::string,std::string>> pageCursors;
    if (ok) {
        std::string cursorCountLine;
        if (readLine(cursorCountLine)) {
            const size_t cursorCount = static_cast<size_t>(std::strtoul(cursorCountLine.c_str(), nullptr, 10));
            if (cursorCount <= 64) { // sanity guard, same ceiling as the frame count above
                pageCursors.reserve(cursorCount);
                bool cursorsOk = true;
                for (size_t i = 0; i < cursorCount; ++i) {
                    std::string left, right;
                    if (!readLine(left) || !readLine(right)) {
                        cursorsOk = false;
                        break;
                    }
                    pageCursors.emplace_back(std::move(left), std::move(right));
                }
                if (!cursorsOk)
                    pageCursors.clear();
            }
        }
    }

    // MainMenu's own left/right tab cursor memory. Same optional-tail treatment as the page
    // cursors above: a parse failure here only loses tab-memory restoration, never the
    // leaf/ancestor restore itself.
    std::string mainMenuLeftItemRead, mainMenuRightItemRead, selectionItemRead;
    if (ok) {
        if (!readLine(mainMenuLeftItemRead) || !readLine(mainMenuRightItemRead)) {
            mainMenuLeftItemRead.clear();
            mainMenuRightItemRead.clear();
        } else {
            readLine(selectionItemRead);   // (only there for a selection list)
        }
    }

    // Fully done with the handle before touching the directory entry — deleting a file out
    // from under a still-open FILE* silently fails on the SD card filesystem, which is exactly
    // what let this file survive indefinitely and re-trigger the restore on every subsequent
    // boot (the infinite-reopen bug). Single-use applies no matter what we read: close first,
    // then delete, regardless of whether parsing succeeded.
    fclose(file);
    deleteFileOrDirectory(OPEN_RETURN_CONTEXT_FILEPATH);

    if (!ok || frames.empty())
        return false;

    out.leaf = frames.back();
    frames.pop_back();
    out.ancestors = std::move(frames);
    out.pageCursors = std::move(pageCursors);
    out.mainMenuLeftItem  = std::move(mainMenuLeftItemRead);
    out.mainMenuRightItem = std::move(mainMenuRightItemRead);
    out.selectionItem     = std::move(selectionItemRead);
    return !out.leaf.packagePath.empty() && isDirectory(out.leaf.packagePath);
}

class PackageMenu; // forward declaration

/**
 * @brief The `SelectionOverlay` class manages the selection overlay functionality.
 *
 * This class handles the selection overlay, allowing users to interact with and select various options.
 * It provides functions for creating the graphical user interface (GUI), handling user input, and executing commands.
 */
class SelectionOverlay : public tsl::Gui {
private:
    std::string filePath, specificKey, pathPattern, pathPatternOn, pathPatternOff, groupingName, lastGroupingName;
    std::string specifiedFooterKey;
    bool toggleState = false;
    std::string packageConfigIniPath;
    std::string commandMode, commandGrouping;

    std::string lastPackageHeader;

    // Variables moved from createUI to class scope
    std::vector<std::string> filesList, filesListOn, filesListOff;
    std::vector<std::string> filterList, filterListOn, filterListOff;
    std::string sourceType, sourceTypeOn, sourceTypeOff;
    std::string jsonPath, jsonPathOn, jsonPathOff;
    std::string jsonKey, jsonKeyOn, jsonKeyOff;
    std::string listPath, listPathOn, listPathOff;
    std::string iniPath, iniPathOn, iniPathOff;
    std::string listString, listStringOn, listStringOff;
    std::string jsonString, jsonStringOn, jsonStringOff;
    std::vector<std::string> selectedItemsList;
    std::string hexPath;

    std::vector<std::vector<std::string>> selectionCommands = {};
    std::vector<std::vector<std::string>> selectionCommandsOn = {};
    std::vector<std::vector<std::string>> selectionCommandsOff = {};
    std::string lastSelectedListItemFooter2;
    std::string toggleStateCondition;
    std::string globalSourceType; // source type declared in the global (non on:/off:) section, if any
    
    std::unordered_map<int, int> toggleCount;
    std::unordered_map<int, bool> currentPatternIsOriginal; 
    // For handling on/off file_source toggle states
    std::unordered_map<int, std::string> currentSelectedItems;
    std::unordered_map<int, bool> isInitialized;

    bool showWidget = false;

    bool usingProgress = false;
    bool isHold = false;
    bool isMini = false;

    size_t maxItemsLimit = 400;     // 0 = uncapped, any other value = max size
    
    // Helper function to apply size limit to any vector
    void applyItemsLimit(std::vector<std::string>& vec) {
        if (maxItemsLimit == 0 || vec.size() <= maxItemsLimit) return;
        vec.resize(maxItemsLimit);
        vec.shrink_to_fit();
    }

public:
    // Scroll memory: one place per selection list
    size_t pageKey() const override { return pageKeyOf(filePath, specificKey); }
    bool logoActive() const override { return false; }

    SelectionOverlay(const std::string& path, const std::string& key, const std::string& footerKey, const std::string& _lastPackageHeader, const std::vector<std::vector<std::string>>& commands, bool showWidget = false)
        : filePath(path), specificKey(key), specifiedFooterKey(footerKey), lastPackageHeader(_lastPackageHeader), selectionCommands(commands), showWidget(showWidget) {
        //std::lock_guard<std::mutex> lock(transitionMutex);
        lastSelectedListItem = nullptr;
        tsl::clearGlyphCacheNow.store(true, release);
    }

    ~SelectionOverlay() {
        //std::lock_guard<std::mutex> lock(transitionMutex);
        dropResultFooterRestore(this); // before the base Gui destructor frees this page's items
        lastSelectedListItem = nullptr;
        tsl::clearGlyphCacheNow.store(true, release);
    }
    
    void processSelectionCommands() {
        if (ult::expandedMemory) maxItemsLimit = 0; // uncapped for loader+
        else if (!ult::limitedMemory) maxItemsLimit = 700; // raise cap for 6MB heap
    
        removeEmptyCommands(selectionCommands);
        toggleStateCondition.clear();
        globalSourceType.clear();
    
        bool inSystemBlock = false;
        bool systemBlockMatches = false;
        std::string currentSection = GLOBAL_STR;

        // Track all source file paths for placeholder replacement
        std::string _iniFilePath;
        std::string _hexFilePath;
        std::string _listString;
        std::string _listFilePath;
        std::string _jsonString;
        std::string _jsonFilePath;
        
        
        // Use string_view for read-only operations to avoid copying
        std::string filterEntry;
        std::vector<std::string> matchedFiles, tempFiles;

        // Tracks whether we've moved past the section's source-declaration commands
        // (file_source, json_file_source, list_file_source, list_source, ini_file_source,
        // json_source) into the per-item execution commands (set-ini-val, set-footer, etc.).
        bool afterSource = false;

        for (auto& cmd : selectionCommands) {

            // Apply placeholder replacements in-place
            for (auto& arg : cmd) {
                replaceGeneralPlaceholders(arg);
            }

            const std::string& commandName = cmd[0]; // Now assigns to string_view - no copy
    
            // System block markers (erista:, mariko:, nx:, ounce:), case-insensitive
            if (const int marker = systemBlockMarker(commandName); marker >= 0) {
                inSystemBlock = true;
                systemBlockMatches = marker;
                continue;
            }
    
            if (!inSystemBlock || systemBlockMatches) {
                
                // visibility_condition is resolved at package-menu render time.
                // toggle_state_condition is stored and evaluated per source row in createUI.
                if (commandName.compare(0, VISIBILITY_CONDITION_PATTERN_LEN, VISIBILITY_CONDITION_PATTERN) == 0) {
                    continue;
                }
                if (commandName.compare(0, TOGGLE_STATE_CONDITION_PATTERN_LEN, TOGGLE_STATE_CONDITION_PATTERN) == 0) {
                    toggleStateCondition = commandName.substr(TOGGLE_STATE_CONDITION_PATTERN_LEN);
                    appendConditionArgs(toggleStateCondition, cmd);
                    continue;
                }
                
                // Optimized pattern matching with bounds checking
                if (commandName.size() > MODE_PATTERN_LEN && 
                           commandName.compare(0, MODE_PATTERN_LEN, MODE_PATTERN) == 0) {
                    commandMode = commandName.substr(MODE_PATTERN_LEN);
                    if (std::find(commandModes.begin(), commandModes.end(), commandMode) == commandModes.end())
                        commandMode = commandModes[0];
                } else if (commandName.size() > GROUPING_PATTERN_LEN && 
                           commandName.compare(0, GROUPING_PATTERN_LEN, GROUPING_PATTERN) == 0) {
                    commandGrouping = commandName.substr(GROUPING_PATTERN_LEN);
                    if (std::find(commandGroupings.begin(), commandGroupings.end(), commandGrouping) == commandGroupings.end())
                        commandGrouping = commandGroupings[0];
                } else if (commandName.size() > SELECTION_MINI_PATTERN_LEN && 
                           commandName.compare(0, SELECTION_MINI_PATTERN_LEN, SELECTION_MINI_PATTERN) == 0) {
                    isMini = (commandName.substr(SELECTION_MINI_PATTERN_LEN) == TRUE_STR);
                } else if (commandName.size() > HOLD_PATTERN_LEN && 
                           commandName.compare(0, HOLD_PATTERN_LEN, HOLD_PATTERN) == 0) {
                    isHold = (commandName.substr(HOLD_PATTERN_LEN) == TRUE_STR);
                } else if (commandName.size() > PROGRESS_PATTERN_LEN && 
                           commandName.compare(0, PROGRESS_PATTERN_LEN, PROGRESS_PATTERN) == 0) {
                    usingProgress = (commandName.substr(PROGRESS_PATTERN_LEN) == TRUE_STR);
                }
    
                if (commandMode == TOGGLE_STR) {
                    if (commandName == "on:")
                        currentSection = ON_STR;
                    else if (commandName == "off:")
                        currentSection = OFF_STR;
                }
    
                if (cmd.size() > 1) {
                    // Apply ALL placeholder replacements using the comprehensive function.
                    //
                    // Always resolved for source-declaring/variable-setting commands (ini_file,
                    // hex_file, list, list_file, json, json_file, and the *_source commands) so
                    // an accumulated variable placeholder (ini_file, hex_file, json, list, if_*,
                    // math, etc.) can be used to compose a later _source path or value, even
                    // after an earlier _source declaration has already run in this section.
                    //
                    // For every other command (regular execution commands like set-ini-val,
                    // set-footer, cp, mv, etc.) we deliberately STOP resolving placeholders once
                    // we're past the first source declaration: those commands are re-resolved
                    // sequentially against LIVE state by interpretAndExecuteCommands at click
                    // time, so resolving them here would bake in stale values captured at the
                    // moment the selection menu was opened instead of at execution time.
                    const bool isSourceSettingCommand =
                        commandName == "ini_file"          || commandName == "hex_file"         ||
                        commandName == "list"              || commandName == "list_file"        ||
                        commandName == "json"              || commandName == "json_file"        ||
                        commandName == "file_source"       || commandName == "json_file_source" ||
                        commandName == "list_file_source"  || commandName == "list_source"      ||
                        commandName == "ini_file_source"   || commandName == "json_source";

                    if (!afterSource || isSourceSettingCommand)
                        applyPlaceholderReplacements(cmd, _hexFilePath, _iniFilePath, _listString, _listFilePath, _jsonString, _jsonFilePath, filePath);
    
                    // Now handle source declarations
                    if (commandName == "ini_file") {
                        _iniFilePath = cmd[1];
                        preprocessPath(_iniFilePath, filePath);
                        continue;
                    } else if (commandName == "hex_file") {
                        _hexFilePath = cmd[1];
                        preprocessPath(_hexFilePath, filePath);
                        continue;
                    } else if (commandName == "list") {
                        _listString = cmd[1];
                        removeQuotes(_listString);
                        continue;
                    } else if (commandName == "list_file") {
                        _listFilePath = cmd[1];
                        preprocessPath(_listFilePath, filePath);
                        continue;
                    } else if (commandName == "json") {
                        _jsonString = cmd[1];
                        removeQuotes(_jsonString);
                        continue;
                    } else if (commandName == "json_file") {
                        _jsonFilePath = cmd[1];
                        preprocessPath(_jsonFilePath, filePath);
                        continue;
                    } else if (commandName == "filter") {
                        // Avoid copying by directly assigning and then processing
                        filterEntry = std::move(cmd[1]); // Move instead of copy
                        removeQuotes(filterEntry);
                        if (sourceType == FILE_STR) {
                            preprocessPath(filterEntry, filePath);
                        }
    
                        if (filterEntry.find('*') != std::string::npos) {
                            // Get files directly into temporary, avoid intermediate storage
                            tempFiles.clear();
                            tempFiles = getFilesListByWildcards(filterEntry, maxItemsLimit);
                            if (currentSection == GLOBAL_STR) {
                                filterList.insert(filterList.end(), 
                                                std::make_move_iterator(tempFiles.begin()),
                                                std::make_move_iterator(tempFiles.end()));
                            } else if (currentSection == ON_STR) {
                                filterListOn.insert(filterListOn.end(), 
                                                  std::make_move_iterator(tempFiles.begin()),
                                                  std::make_move_iterator(tempFiles.end()));
                            } else if (currentSection == OFF_STR) {
                                filterListOff.insert(filterListOff.end(), 
                                                   std::make_move_iterator(tempFiles.begin()),
                                                   std::make_move_iterator(tempFiles.end()));
                            }
                        } else {
                            if (currentSection == GLOBAL_STR)
                                filterList.push_back(std::move(filterEntry));
                            else if (currentSection == ON_STR)
                                filterListOn.push_back(std::move(filterEntry));
                            else if (currentSection == OFF_STR)
                                filterListOff.push_back(std::move(filterEntry));
                        }
                        filterEntry.shrink_to_fit();
                    } else if (commandName == "file_source") {
                        sourceType = FILE_STR;
                        if (currentSection == GLOBAL_STR) {
                            pathPattern = cmd[1];
                            preprocessPath(pathPattern, filePath);
                            // Get files directly, avoid storing in intermediate variable
                            tempFiles.clear();
                            tempFiles = getFilesListByWildcards(pathPattern, maxItemsLimit);
                            filesList.insert(filesList.end(), 
                                           std::make_move_iterator(tempFiles.begin()),
                                           std::make_move_iterator(tempFiles.end()));
                            globalSourceType = FILE_STR;
                        } else if (currentSection == ON_STR) {
                            pathPatternOn = cmd[1];
                            preprocessPath(pathPatternOn, filePath);
                            tempFiles.clear();
                            tempFiles = getFilesListByWildcards(pathPatternOn, maxItemsLimit);
                            filesListOn.insert(filesListOn.end(), 
                                             std::make_move_iterator(tempFiles.begin()),
                                             std::make_move_iterator(tempFiles.end()));
                            sourceTypeOn = FILE_STR;
                        } else if (currentSection == OFF_STR) {
                            pathPatternOff = cmd[1];
                            preprocessPath(pathPatternOff, filePath);
                            tempFiles.clear();
                            tempFiles = getFilesListByWildcards(pathPatternOff, maxItemsLimit);
                            filesListOff.insert(filesListOff.end(), 
                                              std::make_move_iterator(tempFiles.begin()),
                                              std::make_move_iterator(tempFiles.end()));
                            sourceTypeOff = FILE_STR;
                        }
                        afterSource = true;
                    } else if (commandName == "json_file_source") {
                        sourceType = JSON_FILE_STR;
                        if (currentSection == GLOBAL_STR) {
                            jsonPath = cmd[1];
                            preprocessPath(jsonPath, filePath);
                            if (cmd.size() > 2)
                                jsonKey = cmd[2];
                            globalSourceType = JSON_FILE_STR;
                        } else if (currentSection == ON_STR) {
                            jsonPathOn = cmd[1];
                            preprocessPath(jsonPathOn, filePath);
                            sourceTypeOn = JSON_FILE_STR;
                            if (cmd.size() > 2)
                                jsonKeyOn = cmd[2];
                        } else if (currentSection == OFF_STR) {
                            jsonPathOff = cmd[1];
                            preprocessPath(jsonPathOff, filePath);
                            sourceTypeOff = JSON_FILE_STR;
                            if (cmd.size() > 2)
                                jsonKeyOff = cmd[2];
                        }
                        afterSource = true;
                    } else if (commandName == "list_file_source") {
                        sourceType = LIST_FILE_STR;
                        if (currentSection == GLOBAL_STR) {
                            listPath = cmd[1];
                            preprocessPath(listPath, filePath);
                            globalSourceType = LIST_FILE_STR;
                        } else if (currentSection == ON_STR) {
                            listPathOn = cmd[1];
                            preprocessPath(listPathOn, filePath);
                            sourceTypeOn = LIST_FILE_STR;
                        } else if (currentSection == OFF_STR) {
                            listPathOff = cmd[1];
                            preprocessPath(listPathOff, filePath);
                            sourceTypeOff = LIST_FILE_STR;
                        }
                        afterSource = true;
                    } else if (commandName == "list_source") {
                        sourceType = LIST_STR;
                        if (currentSection == GLOBAL_STR) {
                            listString = cmd[1];
                            removeQuotes(listString);
                            globalSourceType = LIST_STR;
                        } else if (currentSection == ON_STR) {
                            listStringOn = cmd[1];
                            removeQuotes(listStringOn);
                            sourceTypeOn = LIST_STR;
                        } else if (currentSection == OFF_STR) {
                            listStringOff = cmd[1];
                            removeQuotes(listStringOff);
                            sourceTypeOff = LIST_STR;
                        }
                        afterSource = true;
                    } else if (commandName == "ini_file_source") {
                        if (currentSection == GLOBAL_STR) {
                            sourceType = INI_FILE_STR;
                            iniPath = cmd[1];
                            preprocessPath(iniPath, filePath);
                            parseSectionsFromIniPattern(iniPath, filesList, maxItemsLimit);
                            iniPath.clear();
                            globalSourceType = INI_FILE_STR;
                        } else if (currentSection == ON_STR) {
                            sourceTypeOn = INI_FILE_STR;
                            iniPathOn = cmd[1];
                            preprocessPath(iniPathOn, filePath);
                            parseSectionsFromIniPattern(iniPathOn, filesListOn, maxItemsLimit);
                            iniPathOn.clear();
                        } else if (currentSection == OFF_STR) {
                            sourceTypeOff = INI_FILE_STR;
                            iniPathOff = cmd[1];
                            preprocessPath(iniPathOff, filePath);
                            parseSectionsFromIniPattern(iniPathOff, filesListOff, maxItemsLimit);
                            iniPathOff.clear();
                        }
                        afterSource = true;
                    } else if (commandName == "json_source") {
                        sourceType = JSON_STR;
                        if (currentSection == GLOBAL_STR) {
                            jsonString = cmd[1];
                            removeQuotes(jsonString);
                            if (cmd.size() > 2) {
                                jsonKey = cmd[2];
                                removeQuotes(jsonKey);
                            }
                            globalSourceType = JSON_STR;
                        } else if (currentSection == ON_STR) {
                            jsonStringOn = cmd[1];
                            removeQuotes(jsonStringOn);
                            sourceTypeOn = JSON_STR;
                            if (cmd.size() > 2) {
                                jsonKeyOn = cmd[2];
                                removeQuotes(jsonKeyOn);
                            }
                        } else if (currentSection == OFF_STR) {
                            jsonStringOff = cmd[1];
                            removeQuotes(jsonStringOff);
                            sourceTypeOff = JSON_STR;
                            if (cmd.size() > 2) {
                                jsonKeyOff = cmd[2];
                                removeQuotes(jsonKeyOff);
                            }
                        }
                        afterSource = true;
                    }
                }

                if (commandMode == TOGGLE_STR) {
                    if (currentSection == GLOBAL_STR) {
                        selectionCommandsOn.push_back(cmd);
                        selectionCommandsOff.push_back(std::move(cmd));
                    } else if (currentSection == ON_STR) {
                        selectionCommandsOn.push_back(std::move(cmd));
                    } else if (currentSection == OFF_STR) {
                        selectionCommandsOff.push_back(std::move(cmd));
                    }
                }
            }
        }
    }

    virtual tsl::elm::Element* createUI() override {
        //std::lock_guard<std::mutex> lock(transitionMutex);
        inSelectionMenu = true;
        loadRootTranslationsFor(filePath);
        
    
        auto* list = new tsl::elm::List();
        packageConfigIniPath = filePath + CONFIG_FILENAME;
        
        commandMode = commandModes[0];
        commandGrouping = commandGroupings[0];
    
        processSelectionCommands();

        // ;toggle_state_condition= on a source toggle switches it to "condition mode":
        // one item list (global source if declared, otherwise on:), with each row's ON/OFF
        // state taken from the condition. Everything below that is specific to this mode is
        // gated on this flag so toggles without a condition behave exactly as before.
        const bool useToggleCondition = (commandMode == TOGGLE_STR && !toggleStateCondition.empty());
        const std::string toggleConditionSourceType = useToggleCondition
            ? (!globalSourceType.empty() ? globalSourceType : sourceTypeOn)
            : std::string();

        if (useToggleCondition && toggleConditionSourceType == FILE_STR) {
            // Filters are compared against file paths ("sdmc:/..."). At parse time a filter is
            // only path-normalized if a file source was already seen, so normalize here too.
            // preprocessPath is idempotent, and this is only done for file sources so list/JSON/INI
            // filters (plain strings, URLs, section names) are never rewritten.
            auto normalizeFilterList = [&](std::vector<std::string>& filters) {
                for (auto& f : filters) {
                    if (!f.empty())
                        preprocessPath(f, filePath);
                }
            };
            normalizeFilterList(filterList);
            normalizeFilterList(filterListOn);
            normalizeFilterList(filterListOff);
        }
    
        std::vector<std::string> selectedItemsListOn, selectedItemsListOff;
        std::string currentPackageHeader;
        
    
        if (commandMode == DEFAULT_STR || commandMode == OPTION_STR) {
            if (sourceType == FILE_STR || sourceType == INI_FILE_STR) {
                selectedItemsList = std::move(filesList);
                filesList.shrink_to_fit();
            }
            else if (sourceType == LIST_STR || sourceType == LIST_FILE_STR) {
                selectedItemsList = (sourceType == LIST_STR) ? stringToList(listString) : readListFromFile(listPath, maxItemsLimit);
                listString.clear();
                listPath.clear();
            }
            else if (sourceType == JSON_STR || sourceType == JSON_FILE_STR) {
                populateSelectedItemsListFromJson(sourceType, (sourceType == JSON_STR) ? jsonString : jsonPath, jsonKey, selectedItemsList);
                jsonPath.clear();
                jsonString.clear();
            }
            applyItemsLimit(selectedItemsList);

        } else if (commandMode == TOGGLE_STR && useToggleCondition) {
            // Condition-backed toggles use a single item list (global source, else on:).
            // globalSourceType is tracked separately because sourceType is also overwritten
            // by sources declared inside on:/off: sections.
            const bool fromGlobal = !globalSourceType.empty();
            const std::string& type = toggleConditionSourceType;
            if (type == FILE_STR || type == INI_FILE_STR) {
                selectedItemsList = std::move(fromGlobal ? filesList : filesListOn);
                (fromGlobal ? filesList : filesListOn).shrink_to_fit();
            }
            else if (type == LIST_STR || type == LIST_FILE_STR) {
                if (type == LIST_STR)
                    selectedItemsList = stringToList(fromGlobal ? listString : listStringOn);
                else
                    selectedItemsList = readListFromFile(fromGlobal ? listPath : listPathOn, maxItemsLimit);
            }
            else if (type == JSON_STR || type == JSON_FILE_STR) {
                const std::string& jsonSrc = (type == JSON_STR) ? (fromGlobal ? jsonString : jsonStringOn)
                                                                : (fromGlobal ? jsonPath : jsonPathOn);
                populateSelectedItemsListFromJson(type, jsonSrc, fromGlobal ? jsonKey : jsonKeyOn, selectedItemsList);
            }
            applyItemsLimit(selectedItemsList);

            // Row rendering (grouping, name handling) keys off sourceType.
            sourceType = type;

        } else if (commandMode == TOGGLE_STR) {
            // Toggles without ;toggle_state_condition= -- original code, unchanged.
            if (sourceTypeOn == FILE_STR || sourceTypeOn == INI_FILE_STR) {
                selectedItemsListOn = std::move(filesListOn);
                filesListOn.shrink_to_fit();
            }
            else if (sourceTypeOn == LIST_STR || sourceTypeOn == LIST_FILE_STR) {
                selectedItemsListOn = (sourceTypeOn == LIST_STR) ? stringToList(listStringOn) : readListFromFile(listPathOn, maxItemsLimit);
                listStringOn.clear();
                listPathOn.clear();
            }
            else if (sourceTypeOn == JSON_STR || sourceTypeOn == JSON_FILE_STR) {
                populateSelectedItemsListFromJson(sourceTypeOn, (sourceTypeOn == JSON_STR) ? jsonStringOn : jsonPathOn, jsonKeyOn, selectedItemsListOn);
                jsonPathOff.clear();
                jsonStringOff.clear();
            }
            applyItemsLimit(selectedItemsListOn);

            if (sourceTypeOff == FILE_STR || sourceTypeOff == INI_FILE_STR) {
                selectedItemsListOff = std::move(filesListOff);
                filesListOff.shrink_to_fit();
            }
            else if (sourceTypeOff == LIST_STR || sourceTypeOff == LIST_FILE_STR) {
                selectedItemsListOff = (sourceTypeOff == LIST_STR) ? stringToList(listStringOff) : readListFromFile(listPathOff, maxItemsLimit);
                listStringOff.clear();
                listPathOff.clear();
            }
            else if (sourceTypeOff == JSON_STR || sourceTypeOff == JSON_FILE_STR) {
                populateSelectedItemsListFromJson(sourceTypeOff, (sourceTypeOff == JSON_STR) ? jsonStringOff : jsonPathOff, jsonKeyOff, selectedItemsListOff);
                jsonPathOff.clear();
                jsonStringOff.clear();
            }
            applyItemsLimit(selectedItemsListOff);

            selectedItemsList.insert(selectedItemsList.end(), selectedItemsListOn.begin(), selectedItemsListOn.end());
            selectedItemsList.insert(selectedItemsList.end(), selectedItemsListOff.begin(), selectedItemsListOff.end());

        }

        if (sourceType == FILE_STR) {
            // One sort with the comparator picked here, rather than three copies of std::sort
            // (one per lambda). Same comparisons in the same order, so the result is identical.
            bool (*pathLess)(const std::string&, const std::string&);
            if (commandGrouping == "split2" || commandGrouping == "split4") {
                pathLess = [](const std::string& a, const std::string& b) {
                    const std::string& parentDirA = getParentDirNameFromPath(a);
                    const std::string& parentDirB = getParentDirNameFromPath(b);
                    return (parentDirA != parentDirB) ? (parentDirA < parentDirB) : (getNameFromPath(a) < getNameFromPath(b));
                };
            } else if (commandGrouping == "split5") {
                pathLess = [](const std::string& a, const std::string& b) {
                    std::string ga = getParentDirNameFromPath(a);
                    std::string gb = getParentDirNameFromPath(b);
                    removeQuotes(ga);
                    removeQuotes(gb);
            
                    const size_t posA = ga.find(" - ");
                    const size_t posB = gb.find(" - ");
            
                    if (posA != posB) {
                        if (posA == std::string::npos) return true;
                        if (posB == std::string::npos) return false;
                    }
            
                    const int cmp = ga.compare(0, posA, gb, 0, posB);
                    if (cmp != 0) return cmp < 0;
            
                    if (posA == std::string::npos) return false;
                    return ga.compare(posA + 3, std::string::npos, gb, posB + 3, std::string::npos) < 0;
                };
            } else {
                pathLess = [](const std::string& a, const std::string& b) {
                    return getNameFromPath(a) < getNameFromPath(b);
                };
            }
            std::sort(selectedItemsList.begin(), selectedItemsList.end(), pathLess);
        }
    
        if (commandGrouping == DEFAULT_STR) {
            std::string cleanSpecificKey = specificKey.substr(1);
            removeTag(cleanSpecificKey);
            addHeader(list, cleanSpecificKey);
            currentPackageHeader = cleanSpecificKey;
        }
        
        size_t pos;
        std::string parentDirName;
        std::string footer;
    
        if (selectedItemsList.empty()) {
            if (commandGrouping != DEFAULT_STR) {
                std::string cleanSpecificKey = specificKey.substr(1);
                removeTag(cleanSpecificKey);
                addHeader(list, cleanSpecificKey);
                currentPackageHeader = cleanSpecificKey;
            }

            addSelectionIsEmptyDrawer(list);
            noClickableItems = true;
        }
    
        std::string tmpSelectedItem;
        const size_t selectedItemsSize = selectedItemsList.size(); // Cache size to avoid repeated calls
        
        
        // Pre-process filtered items for reduced memory imprint
        for (size_t i = 0; i < selectedItemsSize; ++i) {
            std::string& selectedItem = selectedItemsList[i];

            const std::string itemName = getNameFromPath(selectedItem);
            if (itemName.front() == '.') { // Skip hidden items
                selectedItem.clear();
                continue;
            }
            

            if (commandMode == TOGGLE_STR) {
                auto it = std::find(filterListOn.begin(), filterListOn.end(), selectedItem);
                if (it != filterListOn.end()) {
                    filterListOn.erase(it);
                    selectedItem.clear();
                    continue;
                }
                it = std::find(filterListOff.begin(), filterListOff.end(), selectedItem);
                if (it != filterListOff.end()) {
                    filterListOff.erase(it);
                    selectedItem.clear();
                    continue;
                }
                // Global filters only apply to condition-mode toggles, whose items can come from
                // the global source. Toggles without a condition never used global filters, and
                // keep ignoring them so existing packages show the same items as before.
                if (useToggleCondition) {
                    it = std::find(filterList.begin(), filterList.end(), selectedItem);
                    if (it != filterList.end()) {
                        filterList.erase(it);
                        selectedItem.clear();
                        continue;
                    }
                }
            } else {
                auto it = std::find(filterList.begin(), filterList.end(), selectedItem);
                if (it != filterList.end()) {
                    filterList.erase(it);
                    selectedItem.clear();
                    continue;
                }
            }
        }

        filterList = {};
        filterListOn = {};
        filterListOff = {};

        // Lives for this menu build only: each INI referenced by the toggle condition is read
        // once instead of once per row, and nothing can go stale (the menu is rebuilt on reload).
        MenuConditionIniCache toggleConditionIniCache;

        std::string itemName;
        for (size_t i = 0; i < selectedItemsSize; ++i) {
            std::string& selectedItem = selectedItemsList[i];
            

            itemName = getNameFromPath(selectedItem);
            if (itemName.empty()) // Skip empty lines
                continue;
    
            tmpSelectedItem = selectedItem;
            preprocessPath(tmpSelectedItem, filePath);
            if (!isDirectory(tmpSelectedItem))
                dropExtension(itemName);
    
            if (sourceType == FILE_STR) {
                // The heading for each item, by grouping: its folder (split, split2, split5), its
                // own name (split3) or the folder above (split4, the folder being the footer);
                // split2 / 3 / 5 take "Group - Item" apart.
                const char g = (commandGrouping == "split") ? '1' :
                               (commandGrouping.size() == 6 && commandGrouping.compare(0, 5, "split") == 0 &&
                                commandGrouping[5] >= '2' && commandGrouping[5] <= '5') ? commandGrouping[5] : 0;
                if (g) {
                    groupingName = (g == '3') ? getNameFromPath(selectedItem)
                                              : getParentDirNameFromPath(selectedItem, (g == '4') ? 2 : 0);
                    removeQuotes(groupingName);
                    if (g == '4') {
                        itemName = getNameFromPath(selectedItem);
                        dropExtension(itemName);
                        removeQuotes(itemName);
                        trim(itemName);
                        footer = getParentDirNameFromPath(selectedItem);
                        removeQuotes(footer);
                    } else if (g != '1') {
                        pos = groupingName.find(" - ");
                        if (pos != std::string::npos) {
                            itemName = groupingName.substr(pos + 3);
                            groupingName.resize(pos);
                        }
                    }
    
                    if (lastGroupingName != groupingName) {
                        addHeader(list, groupingName);
                        currentPackageHeader = groupingName;
                        lastGroupingName = groupingName;
                    }
                }
            }
    
            if (commandMode == DEFAULT_STR || commandMode == OPTION_STR) {
                if (sourceType != FILE_STR && commandGrouping != "split2" && commandGrouping != "split3" && commandGrouping != "split4" && commandGrouping != "split5") {
                    pos = selectedItem.find(" - ");
                    footer.clear();
                    itemName = selectedItem;
                    if (pos != std::string::npos) {
                        footer = selectedItem.substr(pos + 2);
                        itemName = selectedItem.substr(0, pos);
                    }
                } else if (commandGrouping == "split2") {
                    footer = getNameFromPath(selectedItem);
                    dropExtension(footer);
                }
                
                tsl::elm::ListItem* listItem = new tsl::elm::ListItem(itemName, "", isMini);
                
                // for handling footers that use translations / replacements
                applyLangReplacements(footer, true);
                convertComboToUnicode(footer);
                applyLangReplacements(specifiedFooterKey, true);
                convertComboToUnicode(specifiedFooterKey);
                
                applyLangReplacements(itemName, true);
                convertComboToUnicode(itemName);
                applyLangReplacements(selectedFooterDict[specifiedFooterKey], true);
                convertComboToUnicode(selectedFooterDict[specifiedFooterKey]);
                
                if (commandMode == OPTION_STR) {
                    listItem->setRadioLabelSelector(footer);
                    if (selectedFooterDict[specifiedFooterKey] == itemName) {
                        lastSelectedListItem = listItem;
                        lastSelectedListItemFooter2 = footer;
                        listItem->setValue(CHECKMARK_SYMBOL);
                    } else {
                        if (pos != std::string::npos) {
                            listItem->setValue(footer, true);
                        } else {
                            listItem->setValue(footer);
                        }
                    }
                } else {
                    listItem->setValue(footer, true);
                }

                if (isHold) {
                    listItem->disableClickAnimation();
                    listItem->enableTouchHolding();
                }
                
                listItem->setClickListener([this, i, selectedItem, footer, listItem, currentPackageHeader, itemName](uint64_t keys) {
                    
                    if (runningInterpreter.load(acquire)) {
                        return false;
                    }
                    
                    if (((keys & KEY_A) && !(keys & ~KEY_A & ALL_KEYS_MASK))) {
                        
                        isDownloadCommand.store(false, release);
                        runningInterpreter.store(true, release);
                        
                        auto modifiedCmds = getSourceReplacement(selectionCommands, selectedItem, i, filePath);
                        if (commandMode != OPTION_STR)   // not a radio item: its ✓, then this footer
                            armResultFooterRestore(listItem, footer, true);
                        if (isHold) {
                            lastSelectedListItemFooter = footer;
                            listItem->setValue(INPROGRESS_SYMBOL);
                            lastSelectedListItem = listItem;

                            // Use touch hold start tick if available, otherwise use current tick
                            holdStartTick = armGetSystemTick();

                            storedCommands = std::move(modifiedCmds);
                            lastCommandMode = commandMode;
                            lastCommandIsHold = true;
                            lastKeyName = specificKey;
                            return true;
                        }

                        executeInterpreterCommands(std::move(modifiedCmds), filePath, specificKey);
                        listItem->disableClickAnimation();
                        
                        listItem->setValue(INPROGRESS_SYMBOL);
                        
                        
                        if (commandMode == OPTION_STR) {
                            selectedFooterDict[specifiedFooterKey] = listItem->getText();
                            if (lastSelectedListItem && listItem && lastSelectedListItem != listItem) {
                            
                                lastSelectedListItem->setValue(lastSelectedListItemFooter2, true);
                                
                            }
                            lastSelectedListItemFooter2 = footer;
                            
                        }
                        
                        lastSelectedListItem = listItem;
                        //tsl::shiftItemFocus(listItem);
    
                        lastRunningInterpreter.store(true, std::memory_order_release);
                        if (lastSelectedListItem)
                            lastSelectedListItem->triggerClickAnimation();
                        return true;
                    }
    
                    else if (keys & SCRIPT_KEY && !(keys & ~SCRIPT_KEY & ALL_KEYS_MASK)) {

                        auto modifiedCmds = getSourceReplacement(selectionCommands, selectedItem, i, filePath);
                        applyPlaceholderReplacementsToCommands(modifiedCmds, filePath);
                        //tsl::shiftItemFocus(listItem);
                        tsl::changeTo<ScriptOverlay>(std::move(modifiedCmds), filePath, itemName, "selection", false, currentPackageHeader, showWidget);
                        return true;
                    }
    
                    return false;
                });
                list->addItem(listItem);
    
            } else if (commandMode == TOGGLE_STR) {
                auto* toggleListItem = new tsl::elm::ToggleListItem(itemName, false, ON, OFF, isMini, true);
                toggleListItem->enableShortHoldKey();
                toggleListItem->m_shortHoldKey = SCRIPT_KEY;
    
                bool toggleStateOn;
                if (useToggleCondition) {
                    std::string conditionStr = toggleStateCondition;
                    expandSourcePlaceholders(conditionStr, selectedItem, i);
                    toggleStateOn = evaluateMenuCondition(conditionStr, filePath, &toggleConditionIniCache);
                } else {
                    toggleStateOn = std::find(selectedItemsListOn.cbegin(), selectedItemsListOn.cend(), selectedItem) != selectedItemsListOn.cend();
                }
                toggleListItem->setState(toggleStateOn);

                if (useToggleCondition) {
                    // Package-level semantics: new ON runs on:, new OFF runs off:.
                    // (Toggles without a condition keep their original mapping below.)
                    toggleListItem->setStateChangedListener([this, i, toggleListItem, selectedItem](bool state) {
                        if (runningInterpreter.load(std::memory_order_acquire)) {
                            return;
                        }

                        tsl::Overlay::get()->getCurrentGui()->requestFocus(toggleListItem, tsl::FocusDirection::None);

                        const auto& activeCommands = state ? selectionCommandsOn : selectionCommandsOff;
                        auto modifiedCmds = getSourceReplacement(activeCommands, selectedItem, i, filePath);

                        if (usingProgress)
                            toggleListItem->setValue(INPROGRESS_SYMBOL);

                        nextToggleState = state ? CAPITAL_ON_STR : CAPITAL_OFF_STR;
                        runningInterpreter.store(true, release);
                        lastRunningInterpreter.store(true, release);
                        lastSelectedListItem = toggleListItem;
                        executeInterpreterCommands(std::move(modifiedCmds), filePath, specificKey);
                    });

                    toggleListItem->setScriptKeyListener([this, i, currentPackageHeader, itemName, selectedItem](bool state) {
                        auto modifiedCmds = getSourceReplacement(state ? selectionCommandsOn : selectionCommandsOff, selectedItem, i, filePath);
                        applyPlaceholderReplacementsToCommands(modifiedCmds, filePath);
                        tsl::changeTo<ScriptOverlay>(std::move(modifiedCmds), filePath, itemName, "selection", false, currentPackageHeader, showWidget);
                    });
                } else {
                    toggleListItem->setStateChangedListener([this, i, toggleListItem, selectedItem](bool state) {
                    if (runningInterpreter.load(std::memory_order_acquire)) {
                        return;
                    }

                    
                    tsl::Overlay::get()->getCurrentGui()->requestFocus(toggleListItem, tsl::FocusDirection::None);
                
                    if (toggleCount.find(i) == toggleCount.end()) toggleCount[i] = 0;
                    if (isInitialized.find(i) == isInitialized.end() || !isInitialized[i]) {
                        currentSelectedItems[i] = selectedItem;
                        isInitialized[i] = true;
                        currentPatternIsOriginal[i] = true;  // start in original pattern
                    }
    
                    const auto& activeCommands = !state ? selectionCommandsOn : selectionCommandsOff;
                    const auto& inactiveCommands = !state ? selectionCommandsOff : selectionCommandsOn;
                
                    // Optimized pattern search with early exit
                    std::string oldPattern, newPattern;
                    for (const auto& cmd : inactiveCommands) {
                        if (cmd.size() > 1 && cmd[0] == "file_source") {
                            oldPattern = cmd[1];
                            break; // Early exit once found
                        }
                    }
                    for (const auto& cmd : activeCommands) {
                        if (cmd.size() > 1 && cmd[0] == "file_source") {
                            newPattern = cmd[1];
                            break; // Early exit once found
                        }
                    }
    
                    preprocessPath(oldPattern,filePath);
                    preprocessPath(newPattern,filePath);
    
                    std::string pathToUse;
                    
                    if (toggleCount[i] % 2 == 0) {
                        // Even toggle: use original selectedItemsList[i] (pattern A)
                        pathToUse = selectedItem;
                        currentPatternIsOriginal[i] = true;
                    } else {
                        // Odd toggle: resolve from previous path
                        if (currentPatternIsOriginal[i]) {
                            // currentSelectedItems[i] corresponds to pattern A, resolve to pattern B
                            pathToUse = resolveWildcardFromKnownPath(oldPattern, currentSelectedItems[i], newPattern);
                            currentPatternIsOriginal[i] = false;
                        } else {
                            // currentSelectedItems[i] corresponds to pattern B, resolve back to pattern A
                            pathToUse = resolveWildcardFromKnownPath(newPattern, currentSelectedItems[i], oldPattern);
                            currentPatternIsOriginal[i] = true;
                        }
                    }
                
                    auto modifiedCmds = getSourceReplacement(activeCommands, pathToUse, i, filePath);
                
                    if (sourceType == FILE_STR) {
                        // Optimized search with early exit
                        for (const auto& cmd : modifiedCmds) {
                            if (cmd.size() > 1 && cmd[0] == "sourced_path") {
                                currentSelectedItems[i] = cmd[1];
                                break; // Early exit once found
                            }
                        }
                    }
                    
                    if (usingProgress)
                        toggleListItem->setValue(INPROGRESS_SYMBOL);

                    nextToggleState = !state ? CAPITAL_OFF_STR : CAPITAL_ON_STR;
                    runningInterpreter.store(true, release);
                    lastRunningInterpreter.store(true, release);
                    lastSelectedListItem = toggleListItem;
                    executeInterpreterCommands(std::move(modifiedCmds), filePath, specificKey);
                
                    toggleCount[i]++;
                });
                                
                // Set the script key listener (for SCRIPT_KEY)
                toggleListItem->setScriptKeyListener([this, i, currentPackageHeader, itemName, selectedItem](bool state) {
                    // Initialize currentSelectedItem for this index if it does not exist
                    if (isInitialized.find(i) == isInitialized.end() || !isInitialized[i]) {
                        currentSelectedItems[i] = selectedItem;
                        isInitialized[i] = true;
                    }

                    // Custom logic for SCRIPT_KEY handling
                    auto modifiedCmds = getSourceReplacement(!state ? selectionCommandsOn : selectionCommandsOff, currentSelectedItems[i], i, filePath);
                    applyPlaceholderReplacementsToCommands(modifiedCmds, filePath);
                    //tsl::shiftItemFocus(toggleListItem);
                    tsl::changeTo<ScriptOverlay>(std::move(modifiedCmds), filePath, itemName, "selection", false, currentPackageHeader, showWidget);
                });
                }
    
                list->addItem(toggleListItem);
            }
            selectedItem.clear();
        }

    #if USING_LIVE_LOGGING_DIRECTIVE
        const size_t loggedItems = std::max({selectedItemsList.size(), selectedItemsListOn.size(), selectedItemsListOff.size()});
    #endif
        // clear everything
        selectedItemsList = {};
        selectedItemsListOn = {};
        selectedItemsListOff = {};
        
        if (!packageRootLayerTitle.empty())
            overrideTitle = true;
        if (!packageRootLayerVersion.empty())
            overrideVersion = true;
        
        PackageHeader packageHeader = getPackageHeaderFromIni(filePath + PACKAGE_FILENAME);
        if (!packageHeader.title.empty() && packageRootLayerTitle.empty())
            packageRootLayerTitle = packageHeader.title;
        if (!packageHeader.version.empty() && packageRootLayerVersion.empty())
            packageRootLayerVersion = packageHeader.version;
        if (!packageHeader.color.empty() && packageRootLayerColor.empty())
            packageRootLayerColor = packageHeader.color;
    
        if (packageHeader.title.empty() || overrideTitle)
            packageHeader.title = packageRootLayerTitle;
        if (packageHeader.version.empty() || overrideVersion)
            packageHeader.version = packageRootLayerVersion;
        if (packageHeader.color.empty())
            packageHeader.color = packageRootLayerColor;

        tsl::elm::OverlayFrame* rootFrame;
        
        if (filePath == PACKAGE_PATH) {
           rootFrame = new tsl::elm::OverlayFrame(CAPITAL_ULTRAHAND_PROJECT_NAME, versionLabel);
        } else {
           rootFrame = new tsl::elm::OverlayFrame(
               (!packageHeader.title.empty()) ? packageHeader.title : (!packageRootLayerTitle.empty() ? packageRootLayerTitle : getNameFromPath(filePath)),
               !lastPackageHeader.empty() ? tsl::stripTextTags(lastPackageHeader) : (packageHeader.version != "" ? (!packageRootLayerVersion.empty() ? packageRootLayerVersion : packageHeader.version) + "  Ultrahand Package" : "Ultrahand Package"),
               noClickableItems,
               "",
               packageHeader.color);
        }
    
        list->jumpToItem(jumpItemName, jumpItemValue, jumpItemExactMatch.load(acquire));
        
        rootFrame->setContent(list);
        if (showWidget)
            rootFrame->m_showWidget = true;

    #if USING_LIVE_LOGGING_DIRECTIVE
        // Heap left after building the list (what an item's commands have to work with)
        {
            extern char* fake_heap_start;
            extern char* fake_heap_end;
            const struct mallinfo mi = mallinfo();
            const size_t total = static_cast<size_t>(fake_heap_end - fake_heap_start);
            const size_t used  = static_cast<size_t>(mi.uordblks);
            ult::glass::live::log("selection: %u items (cap %u), heap %lu KB used of %lu KB, %lu KB free",
                (unsigned)loggedItems, (unsigned)maxItemsLimit,
                (unsigned long)(used / 1024), (unsigned long)(total / 1024),
                (unsigned long)((total > used ? total - used : 0) / 1024));
        }
    #endif

        return rootFrame;
    }

    virtual bool handleInput(u64 keysDown, u64 keysHeld, touchPosition touchInput, JoystickPosition leftJoyStick, JoystickPosition rightJoyStick) override {
        
        serviceResultFooterRestore(this);

        if (handleCommandHold(keysDown, keysHeld, filePath)) return true;

        const bool isRunningInterp = runningInterpreter.load(acquire);
        
        if (isRunningInterp) {
            return handleRunningInterpreter(keysDown, keysHeld);
        }
        
        if (lastRunningInterpreter.exchange(false, std::memory_order_acq_rel)) {
            isDownloadCommand.store(false, release);
        
            if (lastSelectedListItem) {
                const bool success = commandSuccess.load(acquire);
        
                if (nextToggleState.empty()) {
                    // No toggle state, just show a check or cross
                    lastSelectedListItem->setValue(success ? CHECKMARK_SYMBOL : CROSSMARK_SYMBOL);
                    if (success) scheduleResultFooterRestore(lastSelectedListItem, CHECKMARK_SYMBOL);   // an X stays
                } else {
                    // Update displayed value
                    lastSelectedListItem->setValue(
                        success
                            ? nextToggleState
                            : (nextToggleState == CAPITAL_ON_STR ? CAPITAL_OFF_STR : CAPITAL_ON_STR)
                    );
        
                    // Update toggle state (single simplified line)
                    static_cast<tsl::elm::ToggleListItem*>(lastSelectedListItem)
                        ->setState(nextToggleState == CAPITAL_ON_STR ? success : !success);
        
                    nextToggleState.clear();
                }
        
                lastSelectedListItem->enableClickAnimation();
            }

            // Anything still only armed did not get scheduled above: forget it
            if (resultFooterRestore.item && !resultFooterRestore.deadlineTick)
                resultFooterRestore = {};
        
            closeInterpreterThread();
            resetPercentages();

            interpreterDoneFeedback();

            return true;
        }
        
        if (handleGoBackAfter()) return true;
        
        // Cache touching state for refresh operations (used in same logical block)
        const bool isTouching = stillTouching.load(acquire);
        
        if (refreshPage.load(acquire) && !isTouching) {
            tsl::swapTo<SelectionOverlay>(filePath, specificKey, specifiedFooterKey, lastPackageHeader, selectionCommands, showWidget);
            refreshPage.store(false, release);
        }
        
        if (refreshPackage.load(acquire) && !isTouching) {
            tsl::goBack();
        }
        
        if (inSelectionMenu) {
            resetSimulatedInputs();
            
            
            // Check touching state again for the key handling (different timing context)
            const bool isTouchingForKeys = stillTouching.load(acquire);
            const bool backKeyPressed = !isTouchingForKeys && (((keysDown & KEY_B) && !(keysHeld & ~KEY_B & ALL_KEYS_MASK)));
            
            if (backKeyPressed) {
                allowSlide.exchange(false, std::memory_order_acq_rel);
                unlockedSlide.exchange(false, std::memory_order_acq_rel);
                inSelectionMenu = false;

                // If refresh-return was requested and we have a return context,
                // swap to a fresh PackageMenu (redraw) and jump to the originating item.
                // Only acts here, in SelectionOverlay — the flag is ignored everywhere else.
                if (refreshReturnAfter.exchange(false, std::memory_order_acq_rel) && !returnContextStack.empty()) {
                    const ReturnContext returnTo = returnContextStack.top();
                    returnContextStack.pop();

                    jumpItemName  = returnTo.option;
                    jumpItemValue.clear();
                    jumpItemExactMatch.store(true, std::memory_order_release);
                    skipJumpReset.store(true, std::memory_order_release);

                    inSubPackageMenu = false;
                    inPackageMenu    = false;
                    returningToPackage = true;
                    lastMenu = "packageMenu";

                    tsl::swapTo<PackageMenu>(
                        SwapDepth(2),
                        returnTo.packagePath,
                        returnTo.sectionName,
                        returnTo.currentPage,
                        returnTo.packageName,
                        returnTo.nestedLayer,
                        returnTo.pageHeader
                    );
                    return true;
                }

                // Normal back: discard the return context pushed at entry and goBack.
                if (!returnContextStack.empty())
                    returnContextStack.pop();
                
                // Determine return destination
                if (filePath == PACKAGE_PATH) {
                    returningToMain = true;
                } else {
                    if (lastPackageMenu == "subPackageMenu") {
                        returningToSubPackage = true;
                    } else {
                        returningToPackage = true;
                    }
                }
                
                // Handle package config footer logic
                if (commandMode == OPTION_STR) {
                    std::string restoreFooter = OPTION_SYMBOL; // default: never-set indicator
                    if (isFile(packageConfigIniPath)) {
                        const auto packageConfigData = getParsedDataFromIniFile(packageConfigIniPath);
                        auto it = packageConfigData.find(specificKey);
                        if (it != packageConfigData.end()) {
                            auto& optionSection = it->second;
                            auto footerIt = optionSection.find(FOOTER_STR);
                            if (footerIt != optionSection.end() &&
                                !footerIt->second.empty() &&
                                footerIt->second.find(NULL_STR) == std::string::npos) {
                                restoreFooter = footerIt->second;
                            }
                        }
                    }
                    if (selectedListItem)
                        selectedListItem->setValue(restoreFooter);
                }

                tsl::goBack();
                return true;
            }
        }
        
        if (returningToSelectionMenu && !(keysDown & KEY_B)){
            returningToSelectionMenu = false;
            inSelectionMenu = true;
        }
        
        handleTriggerExit();
        
        return false;
    }
};

std::vector<std::vector<std::string>> gatherPromptCommands(
    const std::string& dropdownSection,
    std::vector<std::pair<std::string, std::vector<std::vector<std::string>>>>&& options) {
    
    std::vector<std::vector<std::string>> promptCommands;
    
    bool inRelevantSection = false;
    bool isFirstSection = true;
    
    // Pre-define vectors outside loop to avoid repeated allocations
    std::vector<std::string> fillerCommand;
    std::vector<std::string> sectionCommand;
    std::vector<std::string> fullCmd;
    std::vector<std::string> splitParts;
    
    // Pre-allocate filler command (whitespace)
    fillerCommand.push_back("\u00A0");
    
    std::vector<std::vector<std::string>> commands;

    for (auto& nextOption : options) {
        const std::string sectionName = std::move(nextOption.first);
        commands = std::move(nextOption.second);
        
        // Check if this is the start of the relevant section
        if (sectionName == dropdownSection) {
            inRelevantSection = true;
            commands.clear();
            continue;
        }
        
        // Stop capturing if we encounter a new section with no commands (empty section)
        if (inRelevantSection && commands.empty()) {
            break;
        }
        
        // Gather commands if we are in the relevant section
        if (inRelevantSection) {
            // Add section header as a command (with brackets)
            if (!sectionName.empty()) {
                if (!isFirstSection) {
                    promptCommands.push_back(fillerCommand); // Add whitespace separator
                } else {
                    isFirstSection = false;
                }
                
                // Clear and prepare section command
                sectionCommand.clear();
                sectionCommand.push_back("[" + sectionName + "]");
                promptCommands.push_back(sectionCommand);
            }
            
            // Process each command by splitting on spaces
            for (auto& cmd : commands) {
                fullCmd.clear();
                
                for (auto& part : cmd) {
                    splitParts = splitString(part, " ");
                    fullCmd.insert(fullCmd.end(), splitParts.begin(), splitParts.end());
                    part.clear();
                }
                
                if (!fullCmd.empty()) {
                    promptCommands.push_back(fullCmd);
                }
                cmd.clear();
            }
        }
        commands.clear();
    }
    
    // Return placeholder if no commands are found
    if (promptCommands.empty()) {
        promptCommands.push_back({UNAVAILABLE_SELECTION});
    }
    
    return promptCommands;
}


// For returning with menu redrawing


struct CommandSettings {
    bool isMini = false;
    bool isSlot = false;
};

static CommandSettings parseCommandSettings(std::vector<std::vector<std::string>>& commands) {
    CommandSettings settings;
    
    if (commands.empty() || commands.size() > 2) {
        return settings;
    }
    
    bool foundMini = false;
    bool foundMode = false;
    bool modeIsSlot = false;
    bool miniValue = false;
    
    for (const auto& command : commands) {
        {
            const std::string& commandName = command[0];
            const size_t cmdLen = commandName.length();
            
            if (cmdLen > 1 && commandName[0] == ';' && commandName[1] == 'm') {
                // Check for ;mini=
                if (!foundMini && cmdLen >= MINI_PATTERN_LEN + TRUE_STR_LEN && commandName[2] == 'i') {
                    if (parseBoolFlag(commandName, MINI_PATTERN, miniValue)) {
                        foundMini = true;
                    }
                }
                
                // Check for ;mode=
                if (!foundMode && cmdLen >= MODE_PATTERN_LEN + SLOT_STR.length() && commandName[2] == 'o') {
                    if (commandName.compare(0, MODE_PATTERN_LEN, MODE_PATTERN) == 0) {
                        foundMode = true;
                        if (commandName[MODE_PATTERN_LEN] == 's') {
                            modeIsSlot = (commandName.compare(MODE_PATTERN_LEN, SLOT_STR.length(), SLOT_STR) == 0);
                        }
                    }
                }
                
                if (foundMini && foundMode) {
                    break;
                }
            }
        }
    }
    
    // Apply the settings
    if (foundMini) {
        settings.isMini = miniValue;
    } else if (modeIsSlot) {
        settings.isSlot = true;
    }
    
    // Determine if commands should be cleared
    const bool shouldClearCommands = (commands.size() == 1 && (foundMini || foundMode)) ||
                                   (commands.size() == 2 && foundMini && foundMode);
    
    if (shouldClearCommands) {
        commands.clear();
    }
    
    return settings;
}


// Shared handler for the bare `exit` command.  Drains returnContextStack to
// find the originating package, resets all navigation state, and swaps
// directly to MainMenu on the packages tab with the cursor on that package.
// Called from both PackageMenu::handleInput() and ScriptOverlay::handleInput().
// Returns true when the flag was set so the caller can propagate.
[[gnu::noinline]]
static bool handleTriggerReturnToPackages(const std::string& packagePath) {
    if (!triggerReturnToPackages.exchange(false, std::memory_order_acq_rel))
        return false;

    // Walk the forwarder stack to find the root package path.
    // The bottom entry is where the user originally entered from the packages menu;
    // if the stack is empty we are already at the root level.
    std::string rootPkgPath = packagePath;
    while (!returnContextStack.empty()) {
        rootPkgPath = returnContextStack.top().packagePath;
        returnContextStack.pop();
    }

    if (!selectedPackage.empty()) {
        // Launched via --package arg: no packages menu to return to — close normally.
        ult::launchingOverlay.store(true, std::memory_order_release);
        exitingUltrahand.store(true, std::memory_order_release);
        tsl::setNextOverlay(OVERLAY_PATH + "ovlmenu.ovl");
        tsl::Overlay::get()->close();
        return true;
    }

    // Strip trailing slash — getNameFromPath returns "" for trailing-slash paths.
    if (!rootPkgPath.empty() && rootPkgPath.back() == '/')
        rootPkgPath.pop_back();
    comboReturnPackageName = getNameFromPath(rootPkgPath);

    // Reset all navigation state.
    nestedMenuCount = 0;
    inPackageMenu   = false;
    inSubPackageMenu = false;
    inScriptMenu    = false;
    inSelectionMenu = false;
    returningToMain        = true; // changed to true (bug fix)
    returningToHiddenMain  = false;
    jumpItemName.clear();
    jumpItemValue.clear();

    // Route to the correct tab.
    // createPackagesMenu picks up comboReturnPackageName and positions the cursor.
    if (inHiddenMode.load(std::memory_order_acquire)) {
        setUltrahandConfig(IN_HIDDEN_PACKAGE_STR, TRUE_STR);
    } else {
        toPackages = true;
    }

    tsl::swapTo<MainMenu>();
    return true;
}


// SCRIPT_KEY on a trackbar (the three kinds share this): its commands with the source
// replacements for entryIndex and {value} / {index} filled in, opened as a script.
static void openTrackbarScript(const std::vector<std::vector<std::string>>& commands, const std::string& keyName,
                               const std::string& packagePath, const std::string& lastPackageHeader, bool showWidget,
                               size_t entryIndex, const std::string& valueStr, const std::string& indexStr) {
    auto modifiedCmds = getSourceReplacement(commands, keyName, entryIndex, packagePath);

    size_t pos;
    for (auto& cmd : modifiedCmds) {
        for (auto& arg : cmd) {
            pos = 0;
            while ((pos = arg.find(valuePlaceholder, pos)) != std::string::npos) {
                arg.replace(pos, valuePlaceholderLength, valueStr);
                pos += valueStr.length();
            }
            pos = 0;
            while ((pos = arg.find(indexPlaceholder, pos)) != std::string::npos) {
                arg.replace(pos, indexPlaceholderLength, indexStr);
                pos += indexStr.length();
            }
        }
    }

    applyPlaceholderReplacementsToCommands(modifiedCmds, packagePath);

    const bool isFromMainMenu = (packagePath == PACKAGE_PATH);
    tsl::changeTo<ScriptOverlay>(std::move(modifiedCmds), packagePath, keyName, isFromMainMenu ? "main" : "package", false, lastPackageHeader, showWidget);
}

// A table that counts as a header: ;mode=table with ;header=true (read as the section's own
// lines are: the last ;mode= / ;header= counts, the flag by its leading true / false)
static bool isHeaderTable(const std::vector<std::vector<std::string>>& commands) {
    bool table = false, header = false;
    for (const auto& cmd : commands) {
        if (cmd.empty()) continue;
        const std::string& name = cmd[0];
        if (name.size() > MODE_PATTERN_LEN && name.compare(0, MODE_PATTERN_LEN, MODE_PATTERN) == 0)
            table = name.compare(MODE_PATTERN_LEN, std::string::npos, TABLE_STR) == 0;
        else
            parseBoolFlag(name, HEADER_PATTERN, header);
    }
    return table && header;
}

// returns if there are or are not cickable items.
bool drawCommandsMenu(
    tsl::elm::List* list,
    const std::string& packageIniPath,
    const std::string& packageConfigIniPath,
    const PackageHeader& packageHeader,
    const std::string& pageHeader,
    std::string& pageLeftName,
    std::string& pageRightName,
    const std::string& packagePath,
    const std::string& currentPage,
    const std::string& packageName,
    const std::string& dropdownSection,
    const size_t nestedLayer,
    std::string& pathPattern,
    std::string& pathPatternOn,
    std::string& pathPatternOff,
    bool& usingPages,
    const bool packageMenuMode,
    const bool showWidget = false) {

    // The package's config.ini, parsed once for the whole menu instead of once per option.
    // The copy stays in step with the file: the defaults written on a first visit are saved
    // right away.
    std::map<std::string, std::map<std::string, std::string>> packageConfigData;
    bool packageConfigLoaded = false, packageConfigExists = false;
    auto loadPackageConfig = [&]() {
        if (packageConfigLoaded) return;
        packageConfigLoaded = true;
        packageConfigExists = isFile(packageConfigIniPath);
        if (packageConfigExists) packageConfigData = getParsedDataFromIniFile(packageConfigIniPath);
    };
    

    bool toggleStateOn;
    
    bool skipSection = false;
    bool skipSystem = false;
    
    std::string lastSection;
    std::string drawLocation;
    
    std::string commandName;
    std::string commandFooter;
    bool commandFooterHighlight;
    bool commandFooterHighlightDefined;
    std::string commandFooterColor;
    std::string commandTextColor;
    bool isHold;

    std::string commandSystem;
    std::string commandRAMSize;
    std::string commandState;
    std::string commandHOSFirmware;
    std::string commandAMSFirmware;
    std::string commandMode;
    std::string commandGrouping;
    
    std::string currentSection;
    std::string defaultToggleState;
    std::string sourceType, sourceTypeOn, sourceTypeOff;
    
    std::string packageSource;


    std::string optionName;
    std::vector<std::vector<std::string>> commands, commandsOn, commandsOff;
    std::vector<std::vector<std::string>> tableData;
    
    std::string itemName, parentDirName;

    s16 minValue;
    s16 maxValue;
    std::string units;
    size_t steps;
    bool unlockedTrackbar;
    bool onEveryTick;
    std::string footer;
    bool useSelection;
    size_t pos;
    
    bool inSystemBlock, systemBlockMatches;
    bool _inSystemBlock, _systemBlockMatches;
    
    bool hideTableBackground, useHeaderIndent, tableIsHeader;
    size_t tableStartGap, tableEndGap, tableColumnOffset, tableSpacing;
    std::string tableSectionTextColor, tableInfoTextColor, tableAlignment;
    std::string tableWrappingMode;
    std::string tableBgColor;
    bool tableDrawBorder;

    bool useWrappingIndent;

    size_t delimiterPos;

    bool usingProgress;

    bool isPolling;
    bool isScrollableTable;
    bool usingTopPivot, usingBottomPivot;
    bool onlyTables = true;


    std::string commandNameLower;

    std::string cleanOptionName;

    std::string lastPackageHeader;

    bool isMini;
    const bool isDocked = ult::consoleIsDocked();

#if USING_LIVE_LOGGING_DIRECTIVE
    const u64 tMenu0 = armGetSystemTick();   // live log: time spent building this menu
#endif
    // update general placeholders
    updateGeneralPlaceholders();

    std::vector<std::pair<std::string, std::vector<std::vector<std::string>>>> options = loadOptionsFromIni(packageIniPath);
#if USING_LIVE_LOGGING_DIRECTIVE
    const u64 tMenu1 = armGetSystemTick();
    const size_t optionCount = options.size();
#endif
    for (size_t i = 0; i < options.size(); ++i) {
        optionName.clear();
        commands.clear();
        commandsOn.clear();
        commandsOff.clear();
        tableData.clear();

        auto& option = options[i];
        
        optionName = std::move(option.first);
        commands = std::move(option.second);

        // Remove all empty command strings
        removeEmptyCommands(commands);

        footer.clear();
        useSelection = false;

        isMini = false;

        // toggle settings
        usingProgress = false;

        // Table settings
        isPolling = false;
        isScrollableTable = true;
        usingTopPivot = false;
        usingBottomPivot = false;
        hideTableBackground = false;
        useHeaderIndent = false;
        tableIsHeader = false;
        tableStartGap = 20;
        tableEndGap = 9+2;
        tableColumnOffset = 164;
        tableSpacing = 0;
        tableSectionTextColor = DEFAULT_STR;
        tableInfoTextColor = DEFAULT_STR;
        tableAlignment = RIGHT_STR;
        tableWrappingMode = "none";
        useWrappingIndent = false;
        tableBgColor = DEFAULT_STR;
        tableDrawBorder = true;

        // Trackbar settings
        minValue = 0;
        maxValue = 100;
        units.clear();
        steps = 0;
        unlockedTrackbar = false;
        onEveryTick = false;
        commandFooter.clear();
        commandFooterHighlight = false;
        commandFooterHighlightDefined = false;
        commandFooterColor = DEFAULT_STR;
        commandTextColor = DEFAULT_STR;
        isHold = false;
        commandSystem = DEFAULT_STR;
        commandRAMSize = DEFAULT_STR;
        commandState = DEFAULT_STR;
        commandHOSFirmware.clear();
        commandAMSFirmware.clear();
        commandMode = DEFAULT_STR;
        commandGrouping = DEFAULT_STR;
        
        defaultToggleState.clear();
        currentSection = GLOBAL_STR;
        sourceType = DEFAULT_STR;
        sourceTypeOn = DEFAULT_STR;
        sourceTypeOff = DEFAULT_STR;
        
        
        bool isSlot = false;
        bool skipVisibility = false;
        std::string trackbarValue;   // ;value= as written (resolved when the track bar is made)
        size_t trackbarValueAt = 0;  // its line's place in commands: the lines above it count
        std::string trackbarIcon;    // ;icon= (symbol placeholders replaced)
        bool trackbarShowLabel = true;   // ;show_label=
        bool toggleStateConditionSet = false;
        bool toggleStateConditionResult = false;

        if (drawLocation.empty() || (currentPage == drawLocation) || (optionName.front() == '@')) {
            
            // Custom header implementation
            if (!dropdownSection.empty()) {
                if (i == 0) {
                    // Add a section break with small text to indicate the "Commands" section
                    std::string headerTitle = dropdownSection.substr(1);
                    removeTag(headerTitle);

                    addHeader(list, headerTitle);
                    lastPackageHeader = headerTitle;
                    skipSection = true;
                    lastSection = dropdownSection;
                }
                cleanOptionName = optionName;
                removeTag(cleanOptionName);
                if (cleanOptionName == PACKAGE_INFO || cleanOptionName == "Package Info") {
                    if (!skipSection) {
                        lastSection = optionName;
                        addPackageInfo(list, packageHeader);
                    }
                }
                if (optionName.front() == '*' && commands.size() > 0 && commands.size() <= 2) {
                     auto settings = parseCommandSettings(commands);
                     isMini = settings.isMini;
                     isSlot = settings.isSlot;
                }
                if (commands.size() == 0) {
                    if (optionName == dropdownSection)
                        skipSection = false;
                    else
                        skipSection = true;
                    continue;
                }
            } else {
                                
                if (optionName.front() == '*' && commands.size() > 0 && commands.size() <= 2) {
                     auto settings = parseCommandSettings(commands);
                     isMini = settings.isMini;
                     isSlot = settings.isSlot;
                }

                if (commands.size() == 0) {
                    if (optionName.front() == '@') {
                        if (drawLocation.empty()) {
                            pageLeftName = tsl::stripTextTags(optionName.substr(1));
                            drawLocation = LEFT_STR;
                        } else {
                            pageRightName = tsl::stripTextTags(optionName.substr(1));
                            usingPages = true;
                            drawLocation = RIGHT_STR;
                        }
                    } else if (optionName.front() == '*') {
                        if (i == 0) {
                            // Add a section break with small text to indicate the "Commands" section
                            addHeader(list, COMMANDS);
                            lastPackageHeader = COMMANDS;
                            skipSection = false;
                            lastSection = "Commands";
                        }
                        
                        // First, scan for patterns to establish defaults
                        bool foundFooter = false;
                        bool foundFooterHighlight = false;
                        bool foundFooterColor = false;
                        bool foundTextColor = false;
                        
                        for (const auto& command : commands) {
                            {
                                const std::string& _commandName = command[0];
                                const size_t cmdLen = _commandName.length();
                                
                                // Quick check: if starts with ';' and has at least one more char
                                if (cmdLen > 1 && _commandName[0] == ';') {
                                    const char secondChar = _commandName[1];
                                    
                                    switch (secondChar) {
                                        case 'f':
                                            // Could be ;footer=, ;footer_highlight=, or ;footer_color=
                                            if (!foundFooter && cmdLen >= FOOTER_PATTERN_LEN) {
                                                if (_commandName.compare(0, FOOTER_PATTERN_LEN, FOOTER_PATTERN) == 0) {
                                                    commandFooter = _commandName.substr(FOOTER_PATTERN_LEN);
                                                    // Join further arguments (spaces in the footer). A quoted footer
                                                    // arrives entirely in them, so don't start it with a space.
                                                    for (size_t j = 1; j < command.size(); ++j) {
                                                        if (!commandFooter.empty()) commandFooter += ' ';
                                                        commandFooter += command[j];
                                                    }
                                                    removeQuotes(commandFooter);
                                                    foundFooter = true;
                                                }
                                            }
                                            
                                            if (!foundFooterHighlight && cmdLen >= FOOTER_HIGHLIGHT_PATTERN_LEN + TRUE_STR_LEN && _commandName[7] == '_' && _commandName[8] == 'h') {
                                                if (parseBoolFlag(_commandName, FOOTER_HIGHLIGHT_PATTERN, commandFooterHighlight)) {
                                                    commandFooterHighlightDefined = true;
                                                    foundFooterHighlight = true;
                                                }
                                            }

                                            if (!foundFooterColor && cmdLen > FOOTER_COLOR_PATTERN_LEN && _commandName[7] == '_' && _commandName[8] == 'c') {
                                                if (_commandName.compare(0, FOOTER_COLOR_PATTERN_LEN, FOOTER_COLOR_PATTERN) == 0) {
                                                    commandFooterColor = _commandName.substr(FOOTER_COLOR_PATTERN_LEN);
                                                    removeQuotes(commandFooterColor);
                                                    foundFooterColor = true;
                                                }
                                            }
                                            break;
                                        case 't':
                                            // ;text_color=
                                            if (!foundTextColor && cmdLen > TEXT_COLOR_PATTERN_LEN) {
                                                if (_commandName.compare(0, TEXT_COLOR_PATTERN_LEN, TEXT_COLOR_PATTERN) == 0) {
                                                    commandTextColor = _commandName.substr(TEXT_COLOR_PATTERN_LEN);
                                                    removeQuotes(commandTextColor);
                                                    foundTextColor = true;
                                                }
                                            }
                                            break;
                                    }
                                    
                                    // Early exit if everything we look for has been found
                                    if (foundFooter && foundFooterHighlight && foundFooterColor && foundTextColor) {
                                        break;
                                    }
                                }
                            }
                        }
                    
                        // Then, load from config INI (overwrites defaults if they exist)
                        loadPackageConfig();
                        auto optionIt = packageConfigData.find(optionName);
                        if (optionIt != packageConfigData.end()) {
                            auto footerIt = optionIt->second.find(FOOTER_STR);
                            if (footerIt != optionIt->second.end()) {
                                commandFooter = footerIt->second;
                            }
                    
                            // Load footer_highlight from config INI if it exists
                            auto footerHighlightIt = optionIt->second.find(FOOTER_HIGHLIGHT_STR);
                            if (footerHighlightIt != optionIt->second.end()) {
                                commandFooterHighlight = (footerHighlightIt->second == TRUE_STR);
                                commandFooterHighlightDefined = true;
                            }
                        }
                    
                        // override loading of the command footer

                        tsl::elm::ListItem* listItem;
                        if (!commandFooter.empty() && commandFooter != NULL_STR){
                            footer = commandFooter;
                            cleanOptionName = optionName.substr(1);
                            listItem = new tsl::elm::ListItem(cleanOptionName, "", isMini);
                            listItem->enableShortHoldKey();
                            listItem->m_shortHoldKey = SCRIPT_KEY;

                            listItem->setValue(footer, commandFooterHighlightDefined ? !commandFooterHighlight : false); 
                        } else {
                            footer = !isSlot ? DROPDOWN_SYMBOL : OPTION_SYMBOL;
                            cleanOptionName = optionName.substr(1);

                            // Create reference to PackageMenu with dropdownSection set to optionName
                            listItem = new tsl::elm::ListItem(cleanOptionName, footer, isMini);
                            listItem->enableShortHoldKey();
                            listItem->m_shortHoldKey = SCRIPT_KEY;
                        }
                        
                        if (packageMenuMode) {
                            listItem->setClickListener([packagePath, dropdownSection, currentPage, packageName, nestedLayer,
                                packageIniPath, optionName, cleanOptionName, pageHeader, lastPackageHeader, showWidget](s64 keys) {
                                
                                if (runningInterpreter.load(acquire))
                                    return false;

                                if ((keys & KEY_A && !(keys & ~KEY_A & ALL_KEYS_MASK))) {
                                    inPackageMenu = false;

                                    nestedMenuCount++;

                                    // Store return info
                                    pushReturnContext(packagePath, dropdownSection, currentPage, packageName, pageHeader, cleanOptionName, nestedLayer);

                                    tsl::swapTo<PackageMenu>(packagePath, optionName, currentPage, packageName, nestedMenuCount, lastPackageHeader);
                                    
                                    return true;
                                
                                } else if (keys & SCRIPT_KEY && !(keys & ~SCRIPT_KEY & ALL_KEYS_MASK)) {
                                    // Pass all gathered commands to the ScriptOverlay
                                    //tsl::shiftItemFocus(listItem);
                                    tsl::changeTo<ScriptOverlay>(std::move(gatherPromptCommands(optionName, std::move(loadOptionsFromIni(packageIniPath)))), packagePath, optionName, "package", true, lastPackageHeader, showWidget);
                                    return true;
                                }
                                return false;
                            });
                            listItem->disableClickAnimation();
                        } else {
                            listItem->setClickListener([optionName, cleanOptionName, packageIniPath, lastPackageHeader, showWidget](s64 keys) {
                                if (runningInterpreter.load(acquire))
                                    return false;

                                if (simulatedMenu.load(std::memory_order_acquire)) {
                                    keys |= SYSTEM_SETTINGS_KEY;
                                }

                                if ((keys & KEY_A && !(keys & ~KEY_A & ALL_KEYS_MASK))) {
                                    inPackageMenu = false;

                                    //tsl::shiftItemFocus(listItem);
                                    tsl::changeTo<MainMenu>("", optionName);
                                    return true;
                                } else if (keys & SCRIPT_KEY && !(keys & ~SCRIPT_KEY & ALL_KEYS_MASK)) {
                                    
                                    // Gather the prompt commands for the current dropdown section
                                    //tsl::shiftItemFocus(listItem);
                                    tsl::changeTo<ScriptOverlay>(std::move(gatherPromptCommands(optionName, std::move(loadOptionsFromIni(packageIniPath)))), PACKAGE_PATH, optionName, "main", true, lastPackageHeader, showWidget);
                                    return true;
                                } else if (keys & SYSTEM_SETTINGS_KEY && !(keys & ~SYSTEM_SETTINGS_KEY & ALL_KEYS_MASK)) {
                                    setSystemSettingsReturn(cleanOptionName);
                                    return true;
                                }
                                return false;
                            });
                        }
                        if (!commandTextColor.empty() && commandTextColor != DEFAULT_STR)
                            listItem->setTextColor(getRawColor(commandTextColor, tsl::defaultTextColor));
                        if (!commandFooterColor.empty() && commandFooterColor != DEFAULT_STR)
                            listItem->setValueColor(getRawColor(commandFooterColor, tsl::onTextColor));
                        onlyTables = false;
                        list->addItem(listItem);
                        
                        
                        skipSection = true;
                    } else {
                        if (optionName != lastSection) {
                            cleanOptionName = optionName;
                            removeTag(cleanOptionName);
                            if (cleanOptionName == PACKAGE_INFO || cleanOptionName == "Package Info") {
                                if (!skipSection) {
                                    lastSection = optionName;
                                    addPackageInfo(list, packageHeader);
                                }
                            } else {
                                // Add a section break with small text to indicate the "Commands" section
                                addHeader(list, cleanOptionName);
                                lastPackageHeader = cleanOptionName;
                                lastSection = optionName;
                            }
                        }
                        skipSection = false;
                    }
                    
                    
                    continue;
                } else if (i == 0 && !isHeaderTable(commands)) {   // (a header-styled table is the header)
                    // Add a section break with small text to indicate the "Commands" section
                    addHeader(list, COMMANDS);
                    lastPackageHeader = COMMANDS;
                    skipSection = false;
                    lastSection = "Commands";
                }
            }
            
            inSystemBlock = false;
            systemBlockMatches = false;

            // Initial processing of commands (DUPLICATE CODE)
            for (auto& cmd : commands) {
            
                commandName = cmd[0];
                
                // System block markers (erista:, mariko:, nx:, ounce:)
                if (const int marker = systemBlockMarker(commandName); marker >= 0) {
                    inSystemBlock = true;
                    systemBlockMatches = marker;
                    continue;
                }
                
                if (!inSystemBlock || systemBlockMatches) {
                    
                    // Quick check: if starts with ';' and has at least one more char
                    if (commandName.length() > 1 && commandName[0] == ';') {
                        const char secondChar = commandName[1];
                        
                        // Branch on second character for faster pattern matching
                        switch (secondChar) {
                            case 's':
                                if (parseBoolFlag(commandName, SHOW_LABEL_PATTERN, trackbarShowLabel)) continue;
                                if (commandName.compare(0, SYSTEM_PATTERN_LEN, SYSTEM_PATTERN) == 0) {
                                    // A list such as "nx, !erista" is split into arguments at its spaces
                                    commandSystem = commandName.substr(SYSTEM_PATTERN_LEN);
                                    for (size_t j = 1; j < cmd.size(); ++j) {
                                        commandSystem += ' ';
                                        commandSystem += cmd[j];
                                    }
                                    continue;
                                }

                                if (parseBoolFlag(commandName, SCROLLABLE_PATTERN, isScrollableTable)) continue;

                                if (commandName.compare(0, START_GAP_PATTERN_LEN, START_GAP_PATTERN) == 0) {
                                    tableStartGap = ult::stoi(commandName.substr(START_GAP_PATTERN_LEN));
                                    continue;
                                }
                                if (commandName.compare(0, SPACING_PATTERN_LEN, SPACING_PATTERN) == 0) {
                                    tableSpacing = ult::stoi(commandName.substr(SPACING_PATTERN_LEN));
                                    continue;
                                }
                                if (commandName.compare(0, SECTION_TEXT_COLOR_PATTERN_LEN, SECTION_TEXT_COLOR_PATTERN) == 0) {
                                    tableSectionTextColor = commandName.substr(SECTION_TEXT_COLOR_PATTERN_LEN);
                                    continue;
                                }
                                if (commandName.compare(0, STEPS_PATTERN_LEN, STEPS_PATTERN) == 0) {
                                    steps = ult::stoi(commandName.substr(STEPS_PATTERN_LEN));
                                    continue;
                                }
                                break;
                            case 'd':
                                if (commandName.compare(0, DEVICE_STATE_PATTERN_LEN, DEVICE_STATE_PATTERN) == 0) {
                                    commandState = commandName.substr(DEVICE_STATE_PATTERN_LEN);
                                    continue;
                                }
                                break;
                            case 'm':
                                if (commandName.compare(0, MODE_PATTERN_LEN, MODE_PATTERN) == 0) {
                                    commandMode = commandName.substr(MODE_PATTERN_LEN);
                                    if (commandMode.find(TOGGLE_STR) != std::string::npos) {
                                        delimiterPos = commandMode.find('?');
                                        if (delimiterPos != std::string::npos) {
                                            defaultToggleState = commandMode.substr(delimiterPos + 1);
                                        }
                                        commandMode = TOGGLE_STR;
                                    } else if (std::find(commandModes.begin(), commandModes.end(), commandMode) == commandModes.end()) {
                                        commandMode = commandModes[0];
                                    }
                                    continue;
                                }
                                if (parseBoolFlag(commandName, MINI_PATTERN, isMini)) continue;
                                if (commandName.compare(0, MIN_VALUE_PATTERN_LEN, MIN_VALUE_PATTERN) == 0) {
                                    minValue = ult::stoi(commandName.substr(MIN_VALUE_PATTERN_LEN));
                                    continue;
                                }
                                if (commandName.compare(0, MAX_VALUE_PATTERN_LEN, MAX_VALUE_PATTERN) == 0) {
                                    maxValue = ult::stoi(commandName.substr(MAX_VALUE_PATTERN_LEN));
                                    continue;
                                }
                                break;
                                
                            case 'g':
                                if (commandName.compare(0, GROUPING_PATTERN_LEN, GROUPING_PATTERN) == 0) {
                                    commandGrouping = commandName.substr(GROUPING_PATTERN_LEN);
                                    if (std::find(commandGroupings.begin(), commandGroupings.end(), commandGrouping) == commandGroupings.end())
                                        commandGrouping = commandGroupings[0];
                                    continue;
                                }
                                if (commandName.compare(0, END_GAP_PATTERN_ALIAS_LEN, END_GAP_PATTERN_ALIAS) == 0) {
                                    tableEndGap = ult::stoi(commandName.substr(END_GAP_PATTERN_ALIAS_LEN));
                                    continue;
                                }
                                break;
                                
                            case 'f':
                                if (parseBoolFlag(commandName, FOOTER_HIGHLIGHT_PATTERN, commandFooterHighlight)) {
                                    commandFooterHighlightDefined = true;
                                    continue;
                                }
                                if (commandName.compare(0, FOOTER_COLOR_PATTERN_LEN, FOOTER_COLOR_PATTERN) == 0) {
                                    commandFooterColor = commandName.substr(FOOTER_COLOR_PATTERN_LEN);
                                    removeQuotes(commandFooterColor);
                                    continue;
                                }
                                if (commandName.compare(0, FOOTER_PATTERN_LEN, FOOTER_PATTERN) == 0) {
                                    commandFooter = commandName.substr(FOOTER_PATTERN_LEN);
                                    // Join further arguments (spaces in the footer). A quoted footer
                                    // arrives entirely in them, so don't start it with a space.
                                    for (size_t j = 1; j < cmd.size(); ++j) {
                                        if (!commandFooter.empty()) commandFooter += ' ';
                                        commandFooter += cmd[j];
                                    }
                                    removeQuotes(commandFooter);
                                    continue;
                                }
                                break;
                                
                            case 'h':
                                if (commandName.compare(0, HOS_VERSION_PATTERN_LEN, HOS_VERSION_PATTERN) == 0) {
                                    commandHOSFirmware = commandName.substr(HOS_VERSION_PATTERN_LEN);
                                    continue;
                                }
                                if (parseBoolFlag(commandName, HOLD_PATTERN, isHold)) continue;
                                if (parseBoolFlag(commandName, HEADER_INDENT_PATTERN, useHeaderIndent)) continue;
                                if (parseBoolFlag(commandName, HEADER_PATTERN, tableIsHeader)) continue;
                                break;
                                
                            case 'p':
                                if (parseBoolFlag(commandName, PROGRESS_PATTERN, usingProgress)) continue;
                                if (parseBoolFlag(commandName, POLLING_PATTERN, isPolling)) continue;
                                break;
                                
                            case 't':
                                if (parseBoolFlag(commandName, TOP_PIVOT_PATTERN, usingTopPivot)) continue;
                                if (commandName.compare(0, TOGGLE_STATE_CONDITION_PATTERN_LEN, TOGGLE_STATE_CONDITION_PATTERN) == 0) {
                                    std::string conditionStr = commandName.substr(TOGGLE_STATE_CONDITION_PATTERN_LEN);
                                    appendConditionArgs(conditionStr, cmd);
                                    toggleStateConditionResult = evaluateMenuCondition(conditionStr, packagePath);
                                    toggleStateConditionSet = true;
                                    continue;
                                }
                                if (commandName.compare(0, TEXT_COLOR_PATTERN_LEN, TEXT_COLOR_PATTERN) == 0) {
                                    commandTextColor = commandName.substr(TEXT_COLOR_PATTERN_LEN);
                                    removeQuotes(commandTextColor);
                                    continue;
                                }
                                break;
                                
                            case 'b':
                                if (parseBoolFlag(commandName, BOTTOM_PIVOT_PATTERN, usingBottomPivot)) continue;
                                if (commandName.compare(0, BACKGROUND_PATTERN_LEN, BACKGROUND_PATTERN) == 0) {
                                    bool bg = !hideTableBackground;
                                    parseBoolFlag(commandName, BACKGROUND_PATTERN, bg);
                                    hideTableBackground = !bg;
                                    continue;
                                }
                                if (commandName.compare(0, BG_COLOR_PATTERN_LEN, BG_COLOR_PATTERN) == 0) {
                                    tableBgColor = commandName.substr(BG_COLOR_PATTERN_LEN);
                                    removeQuotes(tableBgColor);
                                    continue;
                                }
                                if (parseBoolFlag(commandName, BORDER_PATTERN, tableDrawBorder)) continue;
                                break;
                                
                            case 'e':
                                if (commandName.compare(0, END_GAP_PATTERN_LEN, END_GAP_PATTERN) == 0) {
                                    tableEndGap = ult::stoi(commandName.substr(END_GAP_PATTERN_LEN));
                                    continue;
                                }
                                break;
                                
                            case 'o':
                                if (commandName.compare(0, OFFSET_PATTERN_LEN, OFFSET_PATTERN) == 0) {
                                    tableColumnOffset = ult::stoi(commandName.substr(OFFSET_PATTERN_LEN));
                                    continue;
                                }
                                if (parseBoolFlag(commandName, ON_EVERY_TICK_PATTERN, onEveryTick)) continue;
                                break;
                                
                            case 'i':
                                if (commandName.compare(0, ICON_PATTERN_LEN, ICON_PATTERN) == 0) {
                                    trackbarIcon = commandName.substr(ICON_PATTERN_LEN);
                                    removeQuotes(trackbarIcon);
                                    replaceSymbolPlaceholders(trackbarIcon);
                                    continue;
                                }
                                if (commandName.compare(0, INFO_TEXT_COLOR_PATTERN_LEN, INFO_TEXT_COLOR_PATTERN) == 0) {
                                    tableInfoTextColor = commandName.substr(INFO_TEXT_COLOR_PATTERN_LEN);
                                    continue;
                                }
                                break;
                                
                            case 'a':
                                if (commandName.compare(0, AMS_VERSION_PATTERN_LEN, AMS_VERSION_PATTERN) == 0) {
                                    commandAMSFirmware = commandName.substr(AMS_VERSION_PATTERN_LEN);
                                    continue;
                                }
                                if (commandName.compare(0, ALIGNMENT_PATTERN_LEN, ALIGNMENT_PATTERN) == 0) {
                                    tableAlignment = commandName.substr(ALIGNMENT_PATTERN_LEN);
                                    continue;
                                }
                                break;
                                
                            case 'w':
                                if (commandName.compare(0, WRAPPING_MODE_PATTERN_LEN, WRAPPING_MODE_PATTERN) == 0) {
                                    tableWrappingMode = commandName.substr(WRAPPING_MODE_PATTERN_LEN);
                                    continue;
                                }
                                if (parseBoolFlag(commandName, WRAPPING_INDENT_PATTERN, useWrappingIndent)) continue;
                                break;
                                
                            case 'r':
                                if (commandName.compare(0, RAM_SIZE_GB_PATTERN_LEN, RAM_SIZE_GB_PATTERN) == 0) {
                                    commandRAMSize = commandName.substr(RAM_SIZE_GB_PATTERN_LEN);
                                    if (std::find(commandRAMSizes.begin(), commandRAMSizes.end(), commandRAMSize) == commandRAMSizes.end())
                                        commandRAMSize = commandRAMSizes[0];
                                    continue;
                                }
                                break;
                            case 'u':
                                if (commandName.compare(0, UNITS_PATTERN_LEN, UNITS_PATTERN) == 0) {
                                    units = commandName.substr(UNITS_PATTERN_LEN);
                                    removeQuotes(units);
                                    continue;
                                }
                                if (parseBoolFlag(commandName, UNLOCKED_PATTERN, unlockedTrackbar)) continue;
                                break;
                                
                            case 'v':
                                if (commandName.compare(0, VALUE_PATTERN_LEN, VALUE_PATTERN) == 0) {
                                    // The rest of the line too: a placeholder with spaces was split
                                    trackbarValue = commandName.substr(VALUE_PATTERN_LEN);
                                    for (size_t j = 1; j < cmd.size(); ++j) {
                                        trackbarValue += ' ';
                                        trackbarValue += cmd[j];
                                    }
                                    // Like a command line at this spot: the ini_file / json_file /
                                    // ... lines above it count, the ones below don't
                                    trackbarValueAt = static_cast<size_t>(&cmd - commands.data());
                                    continue;
                                }
                                if (commandName.compare(0, VISIBILITY_CONDITION_PATTERN_LEN, VISIBILITY_CONDITION_PATTERN) == 0) {
                                    std::string conditionStr = commandName.substr(VISIBILITY_CONDITION_PATTERN_LEN);
                                    appendConditionArgs(conditionStr, cmd);
                                    if (!skipVisibility && !evaluateMenuCondition(conditionStr, packagePath))
                                        skipVisibility = true;
                                    continue;
                                }
                                break;
                        }
                        
                        // If we got here, it's a `;` command that didn't match any pattern
                        // Treat it as a comment and skip it
                        continue;
                    }
                    
                    if (commandMode == TOGGLE_STR) {
                        if (commandName.compare(0, 3, "on:") == 0)
                            currentSection = ON_STR;
                        else if (commandName.compare(0, 4, "off:") == 0)
                            currentSection = OFF_STR;
                        
                        if (currentSection == GLOBAL_STR) {
                            commandsOn.push_back(cmd);
                            commandsOff.push_back(cmd);
                        } else if (currentSection == ON_STR) {
                            commandsOn.push_back(cmd);
                        } else if (currentSection == OFF_STR) {
                            commandsOff.push_back(cmd);
                        }
                    } else if (commandMode == TABLE_STR) {
                        tableData.push_back(cmd);
                        continue;
                    } else if (commandMode == TRACKBAR_STR || commandMode == STEP_TRACKBAR_STR || commandMode == NAMED_STEP_TRACKBAR_STR) {
                        continue;
                    }
                    
                    if (cmd.size() > 1) {
                        if (commandName == "file_source") {
                            if (currentSection == GLOBAL_STR) {
                                pathPattern = cmd[1];
                                preprocessPath(pathPattern, packagePath);
                                sourceType = FILE_STR;
                            } else if (currentSection == ON_STR) {
                                pathPatternOn = cmd[1];
                                preprocessPath(pathPatternOn, packagePath);
                                sourceTypeOn = FILE_STR;
                            } else if (currentSection == OFF_STR) {
                                pathPatternOff = cmd[1];
                                preprocessPath(pathPatternOff, packagePath);
                                sourceTypeOff = FILE_STR;
                            }
                        } else if (commandName == "package_source") {
                            packageSource = cmd[1];
                            preprocessPath(packageSource, packagePath);
                        }
                    }
                }
            }

            
            loadPackageConfig();
            if (packageConfigExists) {
                bool shouldSaveINI = false;
                
                // Only sync footer if pattern was provided
                shouldSaveINI |= syncIniValue(packageConfigData, packageConfigIniPath, optionName, FOOTER_STR, commandFooter);
                
                // Always try to load footer_highlight from config.ini if it exists
                auto optionIt = packageConfigData.find(optionName);
                if (optionIt != packageConfigData.end()) {
                    auto footerHighlightIt = optionIt->second.find(FOOTER_HIGHLIGHT_STR);
                    if (footerHighlightIt != optionIt->second.end() && !footerHighlightIt->second.empty()) {
                        // Load the non-empty value from config.ini
                        commandFooterHighlight = (footerHighlightIt->second == TRUE_STR);
                        commandFooterHighlightDefined = true;
                    }
                }
                
                // Only write footer_highlight back if it was defined in package INI but missing/empty in config
                if (commandFooterHighlightDefined && optionIt != packageConfigData.end()) {
                    auto it = optionIt->second.find(FOOTER_HIGHLIGHT_STR);
                    if (it == optionIt->second.end() || it->second.empty()) {
                        packageConfigData[optionName][FOOTER_HIGHLIGHT_STR] = commandFooterHighlight ? TRUE_STR : FALSE_STR;
                        shouldSaveINI = true;
                    }
                }
                
                // Save all changes in one batch write
                if (shouldSaveINI)
                    saveIniFileData(packageConfigIniPath, packageConfigData);
            } else { // write default data if settings are not loaded (no config.ini yet)
                // Only add footer if pattern was provided
                if (!commandFooter.empty() && commandFooter != NULL_STR) {
                    packageConfigData[optionName][FOOTER_STR] = commandFooter;
                }
                // Only add footer_highlight if it was defined in package INI
                if (commandFooterHighlightDefined) {
                    packageConfigData[optionName][FOOTER_HIGHLIGHT_STR] = commandFooterHighlight ? TRUE_STR : FALSE_STR;
                }
                
                // Save the config file once
                if ((!commandFooter.empty() && commandFooter != NULL_STR) || commandFooterHighlightDefined) {
                    saveIniFileData(packageConfigIniPath, packageConfigData);
                    packageConfigExists = true;   // the next options take the branch above
                }
            }
            
            
            // Get Option name and footer
            const std::string originalOptionName = optionName;
            if (!optionName.empty() && optionName[0] == '*') { 
                useSelection = true;
                optionName.erase(0, 1); // Remove first character in-place
                footer = DROPDOWN_SYMBOL;
            } else {
                pos = optionName.find(" - ");
                if (pos != std::string::npos) {
                    footer.assign(optionName, pos + 3, std::string::npos); // Direct assignment from substring
                    optionName.resize(pos); // Truncate in-place instead of substr
                }
            }
            
            if ((commandMode == OPTION_STR) || (commandMode == SLOT_STR) || (commandMode == TOGGLE_STR && !useSelection)) {
                footer = OPTION_SYMBOL;
            }

            // override loading of the command footer
            if (!commandFooter.empty() && commandFooter != NULL_STR)
                footer = commandFooter;

            skipSystem = false;
            if (!systemMatches(commandSystem)) {
                skipSystem = true;
            } else if (commandRAMSize == "4" && is8GBEnabled) {
                skipSystem = true;
            } else if (commandRAMSize == "8" && !is8GBEnabled) {
                skipSystem = true;
            } else if (commandState == DOCKED_STR && !isDocked) {
                skipSystem = true;
            } else if (commandState == HANDHELD_STR && isDocked) {
                skipSystem = true;
            } else if (!commandHOSFirmware.empty() && !checkVersionCondition(commandHOSFirmware, hosVersion)) {
                skipSystem = true;
            } else if (!commandAMSFirmware.empty() && !checkVersionCondition(commandAMSFirmware, amsVersion)) {
                skipSystem = true;
            }
            
            if (!skipSection && !skipSystem && !skipVisibility) { // for skipping the drawing of sections
                // ;value= of a track bar (the three modes end in "trackbar"), resolved here: before
                // the named-step loop below changes commands
                std::string trackbarStart;
                if (!trackbarValue.empty() && commandMode.size() >= 8 &&
                    commandMode.compare(commandMode.size() - 8, 8, "trackbar") == 0)
                    trackbarStart = resolveMenuValue(trackbarValue, commands, trackbarValueAt, packagePath);

                if (commandMode == TABLE_STR) {
                    // A header table (;header_indent=true, or ;header=true without the bar on the left):
                    // laid out as a category header
                    const bool headerLayout = useHeaderIndent || tableIsHeader;
                    if (headerLayout) {
                        tableColumnOffset = 164;
                        tableStartGap = tableEndGap = 17; // for perfect alignment for header tables
                        isScrollableTable = false;
                        lastPackageHeader = getFirstSectionText(tableData, packagePath);
                    }
                    // ;header=true: counts as the last header, as one drawn by an empty section (an
                    // empty section of the same name after it, ending a [*submenu], draws no header)
                    if (tableIsHeader) lastSection = optionName;

                    if (usingTopPivot) {
                        if (list->getLastIndex() == 0)
                            onlyTables = false;

                        addDummyListItem(list);
                    }

                    addTable(list, tableData, packagePath, tableColumnOffset, tableStartGap, tableEndGap, tableSpacing,
                        tableSectionTextColor, tableInfoTextColor, tableInfoTextColor, tableAlignment, hideTableBackground, headerLayout, isPolling, isScrollableTable, tableWrappingMode, useWrappingIndent, tableBgColor, tableDrawBorder, useHeaderIndent);
                    tableData.clear();

                    if (usingBottomPivot) {
                        addDummyListItem(list);
                    }

                    continue;
                } else if (commandMode == TRACKBAR_STR) {
                    onlyTables = false;
                    
                    // Create TrackBarV2 instance and configure it
                    auto trackBar = new tsl::elm::TrackBarV2(optionName, packagePath, minValue, maxValue, units,
                        interpretAndExecuteCommands, getSourceReplacement, commands, originalOptionName, false, false, -1, unlockedTrackbar, onEveryTick);
                    applyTrackbarValue(trackBar, trackbarStart);
                    styleTrackbar(trackBar, trackbarIcon, trackbarShowLabel);
                
                    // Set the SCRIPT_KEY listener
                    trackBar->setScriptKeyListener([commands, keyName = originalOptionName, packagePath, lastPackageHeader, showWidget, trackBar]() {
                        // Use trackbar's CURRENT state instead of reading from file
                        const std::string indexStr = ult::to_string(trackBar->getIndex());
                        openTrackbarScript(commands, keyName, packagePath, lastPackageHeader, showWidget,
                                           ult::stoi(indexStr), ult::to_string(trackBar->getProgress()), indexStr);
                    });
                
                    // Add the TrackBarV2 to the list after setting the necessary listeners
                    list->addItem(trackBar);
                
                    continue;
                } else if (commandMode == STEP_TRACKBAR_STR) {
                    if (steps == 0) { // assign minimum steps
                        steps = std::abs(maxValue - minValue) +1;
                    }
                    onlyTables = false;
                    
                    auto stepTrackBar = new tsl::elm::StepTrackBarV2(optionName, packagePath, steps, minValue, maxValue, units,
                        interpretAndExecuteCommands, getSourceReplacement, commands, originalOptionName, false, unlockedTrackbar, onEveryTick);
                    applyTrackbarValue(stepTrackBar, trackbarStart);
                    styleTrackbar(stepTrackBar, trackbarIcon, trackbarShowLabel);
                    
                    // Set the SCRIPT_KEY listener
                    stepTrackBar->setScriptKeyListener([commands, keyName = originalOptionName, packagePath, lastPackageHeader, showWidget, stepTrackBar]() {
                        // Use stepTrackBar's CURRENT state
                        const std::string indexStr = ult::to_string(stepTrackBar->getIndex());
                        openTrackbarScript(commands, keyName, packagePath, lastPackageHeader, showWidget,
                                           ult::stoi(indexStr), ult::to_string(stepTrackBar->getProgress()), indexStr);
                    });
                    
                    // Add the StepTrackBarV2 to the list
                    list->addItem(stepTrackBar);

                    continue;
                } else if (commandMode == NAMED_STEP_TRACKBAR_STR) {
                    std::vector<std::string> entryList = {};
                    
                    _inSystemBlock = false;
                    _systemBlockMatches = false;
                    
                    for (auto it = commands.begin(); it != commands.end(); /* no increment here */) {
                        auto& cmd = *it;
                        if (cmd.empty()) {
                            it = commands.erase(it);
                            continue;
                        }
                        
                        commandName = cmd[0];
                        
                        if (const int marker = systemBlockMarker(commandName); marker >= 0) {
                            _inSystemBlock = true;
                            _systemBlockMatches = marker;
                            it = commands.erase(it);
                            continue;
                        }
                    
                        if (_inSystemBlock && !_systemBlockMatches) {
                            it = commands.erase(it);
                            continue;
                        }
                    
                        if (cmd.size() > 1) {
                            if (cmd[0] == "list_source") {
                                std::string listString = cmd[1];
                                removeQuotes(listString);
                                entryList = stringToList(listString);
                                break;
                            }
                            else if (cmd[0] == "list_file_source") {
                                std::string listPath = cmd[1];
                                preprocessPath(listPath, packagePath);
                                entryList = readListFromFile(listPath);
                                break;
                            }
                            else if (cmd[0] == "ini_file_source") {
                                std::string iniPath = cmd[1];
                                preprocessPath(iniPath, packagePath);
                                parseSectionsFromIniPattern(iniPath, entryList);
                                // don't break -- continue to accumulate from further ini_file_source lines
                            }
                        }
                    
                        if (cmd.size() > 2) {
                            if (cmd[0] == "json_source") {
                                std::string jsonString = cmd[1];
                                removeQuotes(jsonString);
                                std::string jsonKey = cmd[2];
                                removeQuotes(jsonKey);
                                populateSelectedItemsListFromJson(JSON_STR, jsonString, jsonKey, entryList);
                                break;
                            }
                            else if (cmd[0] == "json_file_source") {
                                std::string jsonPath = cmd[1];
                                preprocessPath(jsonPath, packagePath);
                                std::string jsonKey = cmd[2];
                                removeQuotes(jsonKey);
                                populateSelectedItemsListFromJson(JSON_FILE_STR, jsonPath, jsonKey, entryList);
                                break;
                            }
                        }
                        
                        ++it;
                    }
                    onlyTables = false;

                    // Create NamedStepTrackBarV2 instance and configure it
                    auto namedStepTrackBar = new tsl::elm::NamedStepTrackBarV2(optionName, packagePath, entryList,
                        interpretAndExecuteCommands, getSourceReplacement, commands, originalOptionName, unlockedTrackbar, onEveryTick);
                    applyTrackbarValue(namedStepTrackBar, trackbarStart, &entryList);
                    styleTrackbar(namedStepTrackBar, trackbarIcon, trackbarShowLabel);
                    
                    // Set the SCRIPT_KEY listener
                    namedStepTrackBar->setScriptKeyListener([commands, keyName = originalOptionName, packagePath, entryList=entryList, lastPackageHeader, showWidget, namedStepTrackBar]() {
                        // Use namedStepTrackBar's CURRENT state
                        const size_t entryIndex = std::min(static_cast<size_t>(namedStepTrackBar->getIndex()), entryList.size() - 1);
                        openTrackbarScript(commands, keyName, packagePath, lastPackageHeader, showWidget,
                                           entryIndex, entryList[entryIndex], ult::to_string(namedStepTrackBar->getIndex()));
                    });
                    entryList.clear();
                    
                    // Add the NamedStepTrackBarV2 to the list
                    list->addItem(namedStepTrackBar);

                    continue;
                }

                // Applies ;text_color= / ;footer_color= (rgb888 hex) to any ListItem-derived
                // element, if those directives were set for this item. No-ops otherwise,
                // leaving default/theme colors untouched.
                const auto applyItemColors = [&](tsl::elm::ListItem* itm) {
                    if (!itm) return;
                    if (!commandTextColor.empty() && commandTextColor != DEFAULT_STR)
                        itm->setTextColor(getRawColor(commandTextColor, tsl::defaultTextColor));
                    if (!commandFooterColor.empty() && commandFooterColor != DEFAULT_STR)
                        itm->setValueColor(getRawColor(commandFooterColor, tsl::onTextColor));
                };

                if (useSelection) { // For wildcard commands (dropdown menus)
                    tsl::elm::ListItem* listItem;
                    if ((footer == DROPDOWN_SYMBOL) || (footer.empty()) || footer == commandFooter) {
                        cleanOptionName = optionName;
                        listItem = new tsl::elm::ListItem(cleanOptionName, footer, isMini);
                        listItem->enableShortHoldKey();
                        listItem->m_shortHoldKey = SCRIPT_KEY;
                    }
                    else {
                        cleanOptionName = optionName;
                        listItem = new tsl::elm::ListItem(cleanOptionName, "", isMini);
                        listItem->enableShortHoldKey();
                        listItem->m_shortHoldKey = SCRIPT_KEY;

                        if (commandMode == OPTION_STR)
                            listItem->setValue(footer, commandFooterHighlightDefined ? !commandFooterHighlight : false);
                        else
                            listItem->setValue(footer, commandFooterHighlightDefined ? !commandFooterHighlight : true);
                    }
                    
                    if (footer == UNAVAILABLE_SELECTION || footer == NOT_AVAILABLE_STR || (footer.find(NULL_STR) != std::string::npos))
                        listItem->setValue(UNAVAILABLE_SELECTION, true);
                    if (commandMode == FORWARDER_STR) {

                        const std::string& forwarderPackagePath = getParentDirFromPath(packageSource);
                        const std::string& forwarderPackageIniName = getNameFromPath(packageSource);
                        listItem->setClickListener([commands, keyName = originalOptionName, dropdownSection, packagePath, currentPage, packageName, nestedLayer, cleanOptionName,
                            forwarderPackagePath, forwarderPackageIniName, lastPackageHeader, pageHeader, showWidget, i](s64 keys) mutable {

                            if (simulatedMenu.load(std::memory_order_acquire)) {
                                keys |= SYSTEM_SETTINGS_KEY;
                            }

                            if ((keys & KEY_A && !(keys & ~KEY_A & ALL_KEYS_MASK))) {
                                interpretAndExecuteCommands(std::move(getSourceReplacement(commands, keyName, i, packagePath)), packagePath, keyName);
                                resetPercentages();

                                nestedMenuCount++;

                                if (dropdownSection.empty())
                                    lastPackageMenu = "packageMenu";
                                else
                                    lastPackageMenu = "subPackageMenu";

                                pushReturnContext(packagePath, dropdownSection, currentPage, packageName, pageHeader, cleanOptionName, nestedLayer);
                                


                                allowSlide.exchange(false, std::memory_order_acq_rel);
                                unlockedSlide.exchange(false, std::memory_order_acq_rel);

                                tsl::swapTo<PackageMenu>(forwarderPackagePath, "", LEFT_STR, forwarderPackageIniName, nestedMenuCount, lastPackageHeader);
                                
                                return true;
                            } else if (keys & SCRIPT_KEY && !(keys & ~SCRIPT_KEY & ALL_KEYS_MASK)) {
                                const bool isFromMainMenu = (packagePath == PACKAGE_PATH);
                                
                                std::string selectionItem = keyName;
                                removeTag(selectionItem);

                                //tsl::shiftItemFocus(listItem);

                                // add lines ;mode=forwarder and package_source 'forwarderPackagePath' to front of modifiedCmds
                                tsl::changeTo<ScriptOverlay>(std::move(getSourceReplacement(commands, keyName, i, packagePath)), packagePath, selectionItem, isFromMainMenu ? "main" : "package", true, lastPackageHeader, showWidget);
                                return true;
                            } else if ((packagePath == PACKAGE_PATH) && (keys & SYSTEM_SETTINGS_KEY) && !(keys & ~SYSTEM_SETTINGS_KEY & ALL_KEYS_MASK)) {
                                setSystemSettingsReturn(cleanOptionName);
                                return true;
                            }
                            return false;
                        });
                        listItem->disableClickAnimation();
                    } else {
                        listItem->setClickListener([commands, keyName = originalOptionName, cleanOptionName, dropdownSection, packagePath, packageName,
                            footer, lastSection, listItem, lastPackageHeader, commandMode, showWidget,
                            currentPage, nestedLayer, pageHeader](uint64_t keys) {
                            
                            if (runningInterpreter.load(acquire))
                                return false;

                            if (simulatedMenu.load(std::memory_order_acquire)) {
                                keys |= SYSTEM_SETTINGS_KEY;
                            }

                            if (((keys & KEY_A && !(keys & ~KEY_A & ALL_KEYS_MASK)))) {
                                if (footer != UNAVAILABLE_SELECTION && footer != NOT_AVAILABLE_STR && (footer.find(NULL_STR) == std::string::npos)) {
                                    if (inPackageMenu)
                                        inPackageMenu = false;
                                    if (inSubPackageMenu)
                                        inSubPackageMenu = false;
                                    if (dropdownSection.empty())
                                        lastPackageMenu = "packageMenu";
                                    else
                                        lastPackageMenu = "subPackageMenu";
                                    
                                    selectedListItem = listItem;
                                    
                                    std::string newKey;
                                    // Normalize footer for option-mode checkmark matching:
                                    // SelectionOverlay splits items on " - " and uses only the left
                                    // part (itemName) for comparison. Seed selectedFooterDict with
                                    // that same left part so boot_package-written footers like
                                    // "18 - (0)" correctly match itemName "18".
                                    const auto normalizeFooterKey = [](const std::string& f) -> std::string {
                                        const size_t dashPos = f.find(" - ");
                                        return (dashPos != std::string::npos) ? f.substr(0, dashPos) : f;
                                    };
                                    if (inPackageMenu) {
                                        newKey = lastSection + keyName;
                                        if (selectedFooterDict.find(newKey) == selectedFooterDict.end())
                                            selectedFooterDict[newKey] = normalizeFooterKey(footer);
                                    } else {
                                        newKey = "sub_" + lastSection + keyName;
                                        if (selectedFooterDict.find(newKey) == selectedFooterDict.end())
                                            selectedFooterDict[newKey] = normalizeFooterKey(footer);
                                    }
                                    
                                    if (commandMode == OPTION_STR || commandMode == SLOT_STR) {
                                        jumpItemName.clear();
                                        jumpItemValue = CHECKMARK_SYMBOL;
                                        jumpItemExactMatch.store(true, release);
                                    } else {
                                        jumpItemName.clear();
                                        jumpItemValue.clear();
                                        jumpItemExactMatch.store(true, release);
                                    }

                                    // Opened again after an "open" from it: on the item that was used
                                    if (!reopenSelectionItem.empty()) {
                                        jumpItemName = std::move(reopenSelectionItem);
                                        jumpItemValue.clear();
                                        reopenSelectionItem.clear();
                                    }

                                    //tsl::shiftItemFocus(listItem);

                                    pushReturnContext(packagePath, dropdownSection, currentPage, packageName, pageHeader, cleanOptionName, nestedLayer);
                                    refreshReturnAfter.store(false, std::memory_order_release);

                                    tsl::changeTo<SelectionOverlay>(packagePath, keyName, newKey, lastPackageHeader, commands, showWidget);
                                }
                                return true;
                            } else if (keys & SCRIPT_KEY && !(keys & ~SCRIPT_KEY & ALL_KEYS_MASK)) {
                                const bool isFromMainMenu = (packagePath == PACKAGE_PATH);

                                std::string selectionItem = keyName;
                                removeTag(selectionItem);
                                auto modifiedCmds = commands;
                                applyPlaceholderReplacementsToCommands(modifiedCmds, packagePath);
                                //tsl::shiftItemFocus(listItem);
                                tsl::changeTo<ScriptOverlay>(std::move(modifiedCmds), packagePath, selectionItem, isFromMainMenu ? "main" : "package", true, lastPackageHeader, showWidget);
                                return true;
                            } else if ((packagePath == PACKAGE_PATH) && (keys & SYSTEM_SETTINGS_KEY) && !(keys & ~SYSTEM_SETTINGS_KEY & ALL_KEYS_MASK)) {
                                setSystemSettingsReturn(cleanOptionName);
                                return true;
                            }
                            return false;
                        });
                        if (!reopenSelectionItem.empty() && !reopenSelectionListItem && cleanOptionName == jumpItemName)
                            reopenSelectionListItem = listItem;
                    }
                    onlyTables = false;
                    
                    applyItemColors(listItem);
                    list->addItem(listItem);
                } else { // For everything else
                    
                    const std::string& selectedItem = optionName;
                    
                    // For entries that are paths
                    itemName = getNameFromPath(selectedItem);
                    std::string tmpSelectedItem = selectedItem;
                    preprocessPath(tmpSelectedItem, packagePath);
                    if (!isDirectory(tmpSelectedItem))
                        dropExtension(itemName);
                    parentDirName = getParentDirNameFromPath(selectedItem);
                    if (commandMode == DEFAULT_STR  || commandMode == SLOT_STR || commandMode == OPTION_STR) { // for handiling toggles
                        cleanOptionName = optionName;

                        tsl::elm::ListItem* listItem = new tsl::elm::ListItem(cleanOptionName, "", isMini);
                        listItem->enableShortHoldKey();
                        listItem->m_shortHoldKey = SCRIPT_KEY;

                        if (commandMode == DEFAULT_STR)
                            listItem->setValue(footer, commandFooterHighlightDefined ? !commandFooterHighlight : true);
                        else
                            listItem->setValue(footer, commandFooterHighlightDefined ? !commandFooterHighlight : false);
                        

                        if (isHold) {
                            listItem->disableClickAnimation();
                            listItem->enableTouchHolding();
                        }

                        listItem->setClickListener([i, commands, keyName = originalOptionName, cleanOptionName, packagePath,
                            selectedItem, listItem, lastPackageHeader, commandMode, footer, isHold, showWidget, commandFooterHighlight, commandFooterHighlightDefined](uint64_t keys) {
                            
                            if (runningInterpreter.load(acquire)) {
                                return false;
                            }

                            if (simulatedMenu.load(std::memory_order_acquire)) {
                                keys |= SYSTEM_SETTINGS_KEY;
                            }

                            if (((keys & KEY_A && !(keys & ~KEY_A & ALL_KEYS_MASK)))) {
                                isDownloadCommand.store(false, release);
                                runningInterpreter.store(true, release);

                                auto modifiedCmds = getSourceReplacement(commands, selectedItem, i, packagePath);
                                if (commandMode == DEFAULT_STR) // regular item: result symbol is shown briefly, then this footer
                                    armResultFooterRestore(listItem, footer, commandFooterHighlightDefined ? !commandFooterHighlight : true);
                                if (isHold) {
                                    lastSelectedListItemFooter = footer;
                                    lastFooterHighlight = commandFooterHighlight;  // STORE THE VALUE
                                    lastFooterHighlightDefined = commandFooterHighlightDefined;  // STORE WHETHER IT WAS DEFINED
                                    listItem->setValue(INPROGRESS_SYMBOL);
                                    lastSelectedListItem = listItem;

                                    holdStartTick = armGetSystemTick();
                                    storedCommands = std::move(modifiedCmds);
                                    lastCommandMode = commandMode;
                                    lastCommandIsHold = true;
                                    lastKeyName = keyName;
                                    return true;
                                }

                                executeInterpreterCommands(std::move(modifiedCmds), packagePath, keyName);
                                listItem->setValue(INPROGRESS_SYMBOL);
                                
                                lastSelectedListItem = listItem;
                                lastFooterHighlight = commandFooterHighlight;  // STORE THE VALUE
                                lastFooterHighlightDefined = commandFooterHighlightDefined;  // STORE WHETHER IT WAS DEFINED
                                //tsl::shiftItemFocus(listItem);
                                lastCommandMode = commandMode;
                                lastKeyName = keyName;

                                lastRunningInterpreter.store(true, std::memory_order_release);
                                if (lastSelectedListItem)
                                    lastSelectedListItem->triggerClickAnimation();
                                return true;
                            }  else if (keys & SCRIPT_KEY && !(keys & ~SCRIPT_KEY & ALL_KEYS_MASK)) {
                                const bool isFromMainMenu = (packagePath == PACKAGE_PATH);
                                auto modifiedCmds = getSourceReplacement(commands, selectedItem, i, packagePath);
                                applyPlaceholderReplacementsToCommands(modifiedCmds, packagePath);
                                //tsl::shiftItemFocus(listItem);
                                tsl::changeTo<ScriptOverlay>(std::move(modifiedCmds), packagePath, keyName, isFromMainMenu ? "main" : "package", false, lastPackageHeader, showWidget);
                                return true;
                            } else if ((packagePath == PACKAGE_PATH) && (keys & SYSTEM_SETTINGS_KEY) && !(keys & ~SYSTEM_SETTINGS_KEY & ALL_KEYS_MASK)) {
                                setSystemSettingsReturn(cleanOptionName);
                                return true;
                            }
                            return false;
                        });
                        
                        onlyTables = false;
                        applyItemColors(listItem);
                        list->addItem(listItem);

                    } else if (commandMode == TOGGLE_STR) {
                        cleanOptionName = optionName;

                        auto* toggleListItem = new tsl::elm::ToggleListItem(cleanOptionName, false, ON, OFF, isMini, true);
                        toggleListItem->enableShortHoldKey();
                        toggleListItem->m_shortHoldKey = SCRIPT_KEY;

                        // Set the initial state of the toggle item
                        if (toggleStateConditionSet) {
                            toggleStateOn = toggleStateConditionResult;
                        }
                        else if (!pathPatternOn.empty()){
                            toggleStateOn = isFileOrDirectory(pathPatternOn);
                        }
                        else {
                            if ((footer != CAPITAL_ON_STR && footer != CAPITAL_OFF_STR) && !defaultToggleState.empty()) {
                                if (defaultToggleState == ON_STR)
                                    footer = CAPITAL_ON_STR;
                                else if (defaultToggleState == OFF_STR)
                                    footer = CAPITAL_OFF_STR;
                            }
                            
                            toggleStateOn = (footer == CAPITAL_ON_STR);
                        }
                        

                        toggleListItem->setState(toggleStateOn);

                        if (isHold) {
                            toggleListItem->disableClickAnimation();
                            toggleListItem->enableTouchHolding();
                        }
                        
                        toggleListItem->setStateChangedListener([i, usingProgress, isHold, toggleListItem, commandsOn, commandsOff, keyName = originalOptionName, packagePath,
                            pathPatternOn, pathPatternOff](bool state) {
                            if (runningInterpreter.load(std::memory_order_acquire)) {
                                return;
                            }
                            
                            // Touch holds leave focus alone (as other hold-to-run items do)
                            if (!toggleListItem->isTouchHolding())
                                tsl::Overlay::get()->getCurrentGui()->requestFocus(toggleListItem, tsl::FocusDirection::None);

                            if (isHold) {
                                // Hold-to-toggle: defer execution until hold completes.
                                // onClick already flipped m_state to `state` (the new state).
                                // Revert m_state back to old (!state) while runningInterpreter is still false,
                                // then immediately overwrite the display with INPROGRESS_SYMBOL.
                                toggleListItem->setState(!state);
                                toggleListItem->setValue(INPROGRESS_SYMBOL);

                                // Store old ON/OFF for cancel restoration, with correct highlight.
                                lastSelectedListItemFooter = !state ? CAPITAL_ON_STR : CAPITAL_OFF_STR;
                                lastFooterHighlight = !state;      // ON=true → highlight false; OFF=false → highlight true
                                lastFooterHighlightDefined = true;

                                lastSelectedListItem = toggleListItem;
                                holdStartTick = armGetSystemTick();
                                storedCommands = state ? getSourceReplacement(commandsOn, pathPatternOn, i, packagePath)
                                                       : getSourceReplacement(commandsOff, pathPatternOff, i, packagePath);
                                lastCommandMode = TOGGLE_STR;
                                lastCommandIsHold = true;
                                lastKeyName = keyName;
                                // Pre-set nextToggleState so handleInterpreterCompletion commits correctly on success.
                                nextToggleState = state ? CAPITAL_ON_STR : CAPITAL_OFF_STR;

                                runningInterpreter.store(true, release);
                                return;
                            }
                            
                            if (usingProgress)
                                toggleListItem->setValue(INPROGRESS_SYMBOL);
                            nextToggleState = !state ? CAPITAL_OFF_STR : CAPITAL_ON_STR;
                            lastKeyName = keyName;
                            runningInterpreter.store(true, release);
                            lastRunningInterpreter.store(true, release);
                            lastSelectedListItem = toggleListItem;
                            
                            executeInterpreterCommands(std::move(state ? getSourceReplacement(commandsOn, pathPatternOn, i, packagePath) :
                                getSourceReplacement(commandsOff, pathPatternOff, i, packagePath)), packagePath, keyName);
                            
                        });

                        // Set the script key listener (for SCRIPT_KEY)
                        toggleListItem->setScriptKeyListener([i, commandsOn, commandsOff, keyName = originalOptionName, packagePath,
                            pathPatternOn, pathPatternOff, lastPackageHeader, showWidget](bool state) {

                            const bool isFromMainMenu = (packagePath == PACKAGE_PATH);

                            // Custom logic for SCRIPT_KEY handling
                            auto modifiedCmds = state ? getSourceReplacement(commandsOn, pathPatternOn, i, packagePath) :
                                getSourceReplacement(commandsOff, pathPatternOff, i, packagePath);

                            applyPlaceholderReplacementsToCommands(modifiedCmds, packagePath);

                            //tsl::shiftItemFocus(toggleListItem);
                            tsl::changeTo<ScriptOverlay>(std::move(modifiedCmds), packagePath, keyName, isFromMainMenu ? "main" : "package", false, lastPackageHeader, showWidget);
                        });


                        onlyTables = false;
                        applyItemColors(toggleListItem);
                        list->addItem(toggleListItem);
                    }
                }
            }
        }
    }

    options.clear();
    optionName.clear();
    commands.clear();
    commandsOn.clear();
    commandsOff.clear();
    tableData.clear();

    if (onlyTables) {
        addDummyListItem(list, 1); // assuming a header is always above
    }

#if USING_LIVE_LOGGING_DIRECTIVE
    {
        const u64 tMenu2 = armGetSystemTick();
        ult::glass::live::log("menu: %s page %s: %u options -- package.ini %lu us, commands + items %lu us",
            packageIniPath.c_str(), currentPage.empty() ? "-" : currentPage.c_str(), (unsigned)optionCount,
            (unsigned long)(armTicksToNs(tMenu1 - tMenu0) / 1000), (unsigned long)(armTicksToNs(tMenu2 - tMenu1) / 1000));
    }
#endif
    return onlyTables;
}




/**
 * @brief The `PackageMenu` class handles sub-menu overlay functionality.
 *
 * This class manages sub-menu overlays, allowing users to interact with specific menu options.
 * It provides functions for creating, updating, and navigating sub-menus, as well as handling user interactions related to sub-menu items.
 */
class PackageMenu : public tsl::Gui {
private:
    std::string packagePath, dropdownSection, currentPage, pathReplace, pathReplaceOn, pathReplaceOff;
    std::string filePath, specificKey, pathPattern, pathPatternOn, pathPatternOff, itemName, parentDirName, lastParentDirName;
    bool usingPages = false;
    std::string packageName;
    size_t nestedLayer = 0;
    std::string pageHeader;

    std::string packageIniPath;
    std::string packageConfigIniPath;

public:
    // Scroll memory: one place per package page and submenu
    size_t pageKey() const override { return pageKeyOf(packagePath, dropdownSection, currentPage); }
    bool logoActive() const override { return false; }   // dropdowns / forwarders: the logo is no button

    /**
     * @brief Constructs a `PackageMenu` instance for a specific sub-menu path.
     *
     * Initializes a new instance of the `PackageMenu` class for the given sub-menu path.
     *
     * @param path The path to the sub-menu.
     */
    PackageMenu(const std::string& path, const std::string& sectionName = {}, const std::string& page = LEFT_STR,
        const std::string& _packageName = PACKAGE_FILENAME, const size_t _nestedlayer = 0, const std::string& _pageHeader = {}) :
        packagePath(path), dropdownSection(sectionName), currentPage(page), packageName(_packageName), nestedLayer(_nestedlayer), pageHeader(_pageHeader) {
            //std::lock_guard<std::mutex> lock(transitionMutex);

            if (!skipJumpReset.load(acquire)) {
                jumpItemName.clear();
                jumpItemValue.clear();
                jumpItemExactMatch.store(true, release);
            } else
                skipJumpReset.store(false, release);

            settingsInitialized.exchange(true, acq_rel);
        }

    /**
     * @brief Destroys the `PackageMenu` instance.
     *
     * Cleans up any resources associated with the `PackageMenu` instance.
     */
    ~PackageMenu() {
        //std::lock_guard<std::mutex> lock(transitionMutex);
        dropResultFooterRestore(this); // before the base Gui destructor frees this page's items

        if (returningToMain || returningToHiddenMain || pendingExitPackage.load(std::memory_order_acquire)) {
            lastOpenPackagePath.clear();  // no longer in a package
            tsl::clearGlyphCacheNow.store(true, release);
            clearMemory();

            clearPackageTranslations();
            
            packageRootLayerTitle.clear();
            packageRootLayerVersion.clear();
            packageRootLayerColor.clear();
            overrideTitle = false;
            overrideVersion = false;

            if (isFile(packagePath + EXIT_PACKAGE_FILENAME)) {
                const bool useExitPackage = !(parseValueFromIniSection(PACKAGES_INI_FILEPATH, getNameFromPath(packagePath), USE_EXIT_PACKAGE_STR) == FALSE_STR);
                
                if (useExitPackage) {
                    // Load only the commands from the specific section (bootCommandName)
                    auto exitCommands = loadSpecificSectionFromIni(packagePath + EXIT_PACKAGE_FILENAME, "exit");
                    
                    if (!exitCommands.empty()) {

                        const bool resetCommandSuccess = !commandSuccess.load(std::memory_order_acquire);
                        
                        interpretAndExecuteCommands(std::move(exitCommands), packagePath, "exit");
                        resetPercentages();

                        if (resetCommandSuccess) {
                            commandSuccess.store(false, release);
                        }
                    }
                }
            }
            lastSelectedListItem = nullptr;
        }
    }


    /**
     * @brief Creates the graphical user interface (GUI) for the sub-menu overlay.
     *
     * This function initializes and sets up the GUI elements for the sub-menu overlay,
     * allowing users to interact with specific menu options.
     *
     * @return A pointer to the GUI element representing the sub-menu overlay.
     */
    virtual tsl::elm::Element* createUI() override {
        //std::lock_guard<std::mutex> lock(transitionMutex);
        loadRootTranslationsFor(packagePath);

        if (dropdownSection.empty()){
            inPackageMenu = true;
            lastMenu = "packageMenu";
            lastOpenPackagePath = packagePath;  // track for combo redirect detection
        } else {
            inSubPackageMenu = true;
            lastMenu = "subPackageMenu";
        }

        // Mirror this instance's full navigation context into globals, unconditionally (root
        // or dropdown/sub-menu alike). Read by captureOpenReturnContext() when the "open"
        // package command fires, so it can snapshot exactly where we are right now.
        lastOpenDropdownSection = dropdownSection;
        lastOpenCurrentPage     = currentPage;
        lastOpenPackageName     = packageName;
        lastOpenPageHeader      = pageHeader;
        lastOpenNestedLayer     = nestedLayer;

        reopenSelectionListItem = nullptr;   // (this page's, set as it is built)

        auto* list = new tsl::elm::List();

        packageIniPath = packagePath + packageName;
        packageConfigIniPath = packagePath + CONFIG_FILENAME;

        PackageHeader packageHeader = getPackageHeaderFromIni(packageIniPath);
        
        const bool showWidget = (!packageHeader.show_widget.empty() && packageHeader.show_widget == TRUE_STR);
        
        std::string pageLeftName, pageRightName;
        bool noClickableItems = drawCommandsMenu(list, packageIniPath, packageConfigIniPath, packageHeader, this->pageHeader, pageLeftName, pageRightName,
            this->packagePath, this->currentPage, this->packageName, this->dropdownSection, this->nestedLayer,
            this->pathPattern, this->pathPatternOn, this->pathPatternOff, this->usingPages, true, showWidget
        );
        

        if (nestedLayer == 0) {

            if (!packageRootLayerTitle.empty())
                overrideTitle = true;
            if (!packageRootLayerVersion.empty())
                overrideVersion = true;

            if (!packageHeader.title.empty() && packageRootLayerTitle.empty())
                packageRootLayerTitle = packageHeader.title;
            if (!packageHeader.display_title.empty())
                packageRootLayerTitle = packageHeader.display_title;
            if (!packageHeader.version.empty() && packageRootLayerVersion.empty())
                packageRootLayerVersion = packageHeader.version;
            if (!packageHeader.color.empty() && packageRootLayerColor.empty())
                packageRootLayerColor = packageHeader.color;
        }
        if (packageHeader.title.empty() || overrideTitle)
            packageHeader.title = packageRootLayerTitle;
        if (!packageHeader.display_title.empty() || overrideTitle)
            packageHeader.display_title = packageRootLayerTitle;
        if (packageHeader.version.empty() || overrideVersion)
            packageHeader.version = packageRootLayerVersion;
        if (packageHeader.color.empty())
            packageHeader.color = packageRootLayerColor;

        auto* rootFrame = new tsl::elm::OverlayFrame(
           (!packageHeader.title.empty()) ? packageHeader.title : (!packageRootLayerTitle.empty() ? packageRootLayerTitle : getNameFromPath(packagePath)),
           ((!pageHeader.empty() && packageHeader.show_version != TRUE_STR) ? tsl::stripTextTags(pageHeader) : (packageHeader.version != "" ? (!packageRootLayerVersion.empty() ? packageRootLayerVersion : packageHeader.version) + " "+DIVIDER_SYMBOL+" Ultrahand Package" : "Ultrahand Package")),
           noClickableItems,
           "",
           packageHeader.color,
           (usingPages && currentPage == RIGHT_STR) ? pageLeftName : "",
           (usingPages && currentPage == LEFT_STR) ? pageRightName : ""
        );

        list->jumpToItem(jumpItemName, jumpItemValue, jumpItemExactMatch);
        rootFrame->setContent(list);
        if (showWidget)
            rootFrame->m_showWidget = true;
        return rootFrame;
    }

    // Back from an overlay that an item of a selection list opened: the list opens again over this
    // page before its first frame is drawn, as a click on it does (without the sound and click).
    virtual void update() override {
        if (reopenSelectionItem.empty()) return;
        if (tsl::elm::ListItem* const item = std::exchange(reopenSelectionListItem, nullptr))
            item->tsl::elm::Element::onClick(KEY_A);
        reopenSelectionItem.clear();   // (the list isn't there any more, or can't be opened)
    }

    /**
     * @brief Handles user input for the sub-menu overlay.
     *
     * Processes user input and responds accordingly within the sub-menu overlay.
     * Captures key presses and performs actions based on user interactions.
     *
     * @param keysDown A bitset representing keys that are currently pressed.
     * @param keysHeld A bitset representing keys that are held down.
     * @param touchInput Information about touchscreen input.
     * @param leftJoyStick Information about the left joystick input.
     * @param rightJoyStick Information about the right joystick input.
     * @return `true` if the input was handled within the overlay, `false` otherwise.
     */
    virtual bool handleInput(uint64_t keysDown, uint64_t keysHeld, touchPosition touchInput, JoystickPosition leftJoyStick, JoystickPosition rightJoyStick) override {
        serviceResultFooterRestore(this);
        
        if (handleCommandHold(keysDown, keysHeld, packagePath)) return true;
        

        const bool isRunningInterp = runningInterpreter.load(acquire);
        const bool isTouching = stillTouching.load(acquire);
        
        if (isRunningInterp) {
            return handleRunningInterpreter(keysDown, keysHeld);
        }
            
        if (lastRunningInterpreter.exchange(false, std::memory_order_acq_rel)) {
            handleInterpreterCompletion(packageConfigIniPath, this);
            return true;
        }

        if (ult::refreshWallpaperNow.exchange(false, std::memory_order_acq_rel))
            handleWallpaperReload();
    
        if (ult::refreshCombos.exchange(false, std::memory_order_acq_rel))
            tsl::hlp::loadEntryKeyCombos();

        if (handleGoBackAfter()) return true;
    
        if (!returningToPackage && !isTouching) {
            if (refreshPage.exchange(false, std::memory_order_acq_rel)) {
                
                // Function to handle the transition and state resetting
                auto handleMenuTransition = [&] {
                    
                    inSubPackageMenu = false;
                    inPackageMenu = false;

                    tsl::swapTo<PackageMenu>(packagePath, dropdownSection, currentPage, packageName, nestedLayer, pageHeader);
                };
                
                if (inPackageMenu) {
                    handleMenuTransition();
                    inPackageMenu = true;
                    return true;
                } 
                else if (inSubPackageMenu) {
                    handleMenuTransition();
                    inSubPackageMenu = true;
                    return true;
                }
            }
            if (refreshPackage.load(acquire)) {
                if (nestedMenuCount == nestedLayer) {
    
                    tsl::swapTo<PackageMenu>(SwapDepth(nestedMenuCount+1), packagePath, "");
                    nestedMenuCount = 0;
                    inPackageMenu = true;
                    inSubPackageMenu = false;
                    refreshPackage.store(false, release);
                    return true;
                }
            }
        }
        
        if (usingPages) {
            simulatedMenu.exchange(false, std::memory_order_acq_rel);
            
            //bool wasSimulated = false;
            {
                if (simulatedNextPage.exchange(false, std::memory_order_acq_rel)) {
                    if (currentPage == LEFT_STR) {
                        keysDown |= KEY_DRIGHT;
                    }
                    else if (currentPage == RIGHT_STR) {
                        keysDown |= KEY_DLEFT;
                    }
                    //wasSimulated = true;
                }
            }
    
            // Cache slide-related values
            
            const bool onTrack = onTrackBar.load(acquire);
            const bool slideAllowed = allowSlide.load(acquire);
            const bool slideUnlocked = unlockedSlide.load(acquire);
            const bool slideCondition = ((!slideAllowed && onTrack && !slideUnlocked) || (onTrack && keysHeld & KEY_R)) || !onTrack;
            
            // Helper lambda for slide transitions
            auto resetSlideState = [&]() {
                allowSlide.store(false, release);
                unlockedSlide.store(false, release);
            };
    
            if (currentPage == LEFT_STR || currentPage == RIGHT_STR) {
                const bool onLeftPage = (currentPage == LEFT_STR);
                const u64 navKey = onLeftPage ? KEY_RIGHT : KEY_LEFT;
                const std::string& destPage = onLeftPage ? RIGHT_STR : LEFT_STR;
                if (!isTouching && slideCondition && (keysDown & navKey) &&
                    (!onTrack ? !(keysHeld & ~navKey & ALL_KEYS_MASK) : !(keysHeld & ~KEY_R & ~navKey & ALL_KEYS_MASK))) {
                    {
                        //bool expected = false;
                        //if (tsl::elm::s_swapPending.compare_exchange_strong(
                        //        expected, true, std::memory_order_acq_rel)) {
                        //    tsl::swapTo<PackageMenu>(packagePath, dropdownSection, destPage, packageName, nestedLayer, pageHeader);
                        //    resetSlideState();
                        //    //if (!wasSimulated)
                        //    //    triggerNavigationFeedback();
                        //    //else {
                        //    //    triggerRumbleClick.store(true, release);
                        //    //    signalHaptics();
                        //    //}
                        //    triggerNavigationFeedback();
                        //}
                        // Ensure pkgPageCursors has an entry for this nesting level
                        //if (usePageRecall) {
                        {
                            while (pkgPageCursors.size() <= static_cast<size_t>(nestedLayer))
                                pkgPageCursors.emplace_back("", "");
                            while (pkgPageOffsets.size() < 2 * (static_cast<size_t>(nestedLayer) + 1))
                                pkgPageOffsets.push_back(kNoPageOffset);
                            // Save cursor + scroll position for the page we're leaving; restore both
                            // for the page we're entering
                            u32* const offs = &pkgPageOffsets[2 * static_cast<size_t>(nestedLayer)];   // [0] left, [1] right
                            if (onLeftPage) {
                                pkgPageCursors[nestedLayer].first  = s_lastFocusedItemText;
                                offs[0] = toPageOffset(tsl::elm::s_lastListOffset);
                                jumpItemName = pkgPageCursors[nestedLayer].second;
                                tsl::elm::setJumpOffsetHint(jumpItemName, fromPageOffset(offs[1]));
                            } else {
                                pkgPageCursors[nestedLayer].second = s_lastFocusedItemText;
                                offs[1] = toPageOffset(tsl::elm::s_lastListOffset);
                                jumpItemName = pkgPageCursors[nestedLayer].first;
                                tsl::elm::setJumpOffsetHint(jumpItemName, fromPageOffset(offs[0]));
                            }
                            jumpItemValue.clear();
                            jumpItemExactMatch.store(false, release);
                            skipJumpReset.store(true, release);
                        }
                        tsl::swapTo<PackageMenu>(packagePath, dropdownSection, destPage, packageName, nestedLayer, pageHeader);
                        resetSlideState();
                        triggerNavigationFeedback();

                        return true;
                    }
                }
            }
        }
        
        // Common back key condition
        const bool backKeyPressed = !isTouching && (((keysDown & KEY_B) && !(keysHeld & ~KEY_B & ALL_KEYS_MASK)));
        
        // Helper lambda for common back key handling logic
        auto handleBackKeyCommon = [&]() {
            allowSlide.exchange(false, std::memory_order_acq_rel);
            unlockedSlide.exchange(false, std::memory_order_acq_rel);
            
            // Check if we have return context items to process first
            if (!returnContextStack.empty()) {
                // Don't set returning flags yet - let the return context handle navigation
                return false; // Let tryReturnContext() handle this
            }
    

            if (nestedMenuCount == 0) {
                inPackageMenu = false;
                //if (usePageRecall) pkgPageCursors.clear();
                pkgPageCursors.clear(); // returning to main menu: discard all package page cursors
                pkgPageOffsets.clear();
                if (!inHiddenMode.load(std::memory_order_acquire))
                    returningToMain = true;
                else
                    returningToHiddenMain = true;
                
                if (!selectedPackage.empty()) {
                    while (!returnContextStack.empty()) {
                        returnContextStack.pop();
                    }
                    exitingUltrahand.store(true, release);
                    // A notification is showing: hide and wait for it, as ovlmenu does (no
                    // relaunch now, so no blink). ovlmenu is launched when it ends.
                    if (tsl::notification && tsl::notification->isActive()) {
                        tsl::Overlay::get()->closeAfter();
                        tsl::Overlay::get()->hide(true);
                        startRootExitCommands();
                        return true;
                    }
                    ult::launchingOverlay.store(true, std::memory_order_release);
                    tsl::setNextOverlay(OVERLAY_PATH+"ovlmenu.ovl");
                    tsl::Overlay::get()->close();
                    return true;
                }
            }
            if (nestedMenuCount > 0) {
                nestedMenuCount--;
                // Discard page cursors for the level we just left
                //if (usePageRecall && (pkgPageCursors.size() > static_cast<size_t>(nestedMenuCount + 1)))
                if (pkgPageCursors.size() > static_cast<size_t>(nestedMenuCount + 1))
                    pkgPageCursors.resize(nestedMenuCount + 1);
                if (lastPackageMenu == "subPackageMenu") {
                    returningToSubPackage = true;
                } else {
                    returningToPackage = true;
                }
            }
            return false;
        };
        
        // Helper lambda for main menu return handling
        auto handleMainMenuReturn = [&]() {
            if (returningToMain || returningToHiddenMain) {
                if (returningToHiddenMain) {
                    setUltrahandConfig(IN_HIDDEN_PACKAGE_STR, TRUE_STR);
                }

                jumpItemName.clear();
                jumpItemValue.clear();

                tsl::swapTo<MainMenu>();

            } else {
                tsl::goBack();
            }
        };
    
        // Helper lambda for return context handling  
        auto tryReturnContext = [&]() -> bool {
            if (!returnContextStack.empty()) {
                ReturnContext returnTo = returnContextStack.top();
                returnContextStack.pop();
                
                // Decrement nestedMenuCount when returning via context
                if (nestedMenuCount > 0)
                    nestedMenuCount--;
                // Discard page cursors for the level we just left
                //if (usePageRecall && pkgPageCursors.size() > static_cast<size_t>(nestedMenuCount + 1))
                if (pkgPageCursors.size() > static_cast<size_t>(nestedMenuCount + 1))
                    pkgPageCursors.resize(nestedMenuCount + 1);
                
                jumpItemName = returnTo.option;
                jumpItemValue.clear();
                jumpItemExactMatch = false;
                skipJumpReset.store(true, std::memory_order_release);
                
                // Set appropriate states for return
                inSubPackageMenu = false;
                inPackageMenu = false;  
                returningToPackage = true;
                lastMenu = "packageMenu";
                
                tsl::swapTo<PackageMenu>(
                    SwapDepth(2),
                    returnTo.packagePath,      // Where we came FROM
                    returnTo.sectionName,      // Source section
                    returnTo.currentPage,      // Source page
                    returnTo.packageName,      // Source package
                    returnTo.nestedLayer,      // Source nesting level
                    returnTo.pageHeader        // Source header
                );
                return true;
            }
            return false;
        };
        
        // Helper lambda for normal back navigation
        auto handleNormalBack = [&]() -> bool {
            if (handleBackKeyCommon()) return true;
            
            // Try return context first (for forwarders)
            if (tryReturnContext()) return true;
            
            // Normal back navigation
            if (nestedMenuCount == 0) {
                handleMainMenuReturn();
            } else {
                tsl::goBack();
            }
            return true;
        };
        
        // Handle main package menu (dropdownSection is empty)
        if (!returningToPackage && inPackageMenu && nestedMenuCount == nestedLayer) {
            resetSimulatedInputs();
            
            if (backKeyPressed) {
                return handleNormalBack();
            }
        }
        
        // Handle sub-package menu (dropdownSection is not empty)
        if (!returningToSubPackage && inSubPackageMenu) {
            resetSimulatedInputs();
            
            if (backKeyPressed) {
                allowSlide.exchange(false, std::memory_order_acq_rel);
                unlockedSlide.exchange(false, std::memory_order_acq_rel);
                
                // Try return context first, fallback to normal navigation
                if (tryReturnContext()) return true;
                
                inSubPackageMenu = false;
                returningToPackage = true;
                lastMenu = "packageMenu";
                tsl::goBack();
                return true;
            }
        }
        
        if (returningToPackage && !returningToSubPackage && !(keysDown & KEY_B)){
            lastPackageMenu.clear();
            returningToPackage = false;
            returningToSubPackage = false;
            inPackageMenu = true;
            inSubPackageMenu = false;
        }
        
        if (returningToSubPackage && !(keysDown & KEY_B)){
            lastPackageMenu.clear();
            returningToPackage = false;
            returningToSubPackage = false;
            inPackageMenu = false;
            inSubPackageMenu = true;
        }
        
        if (triggerExit.exchange(false, std::memory_order_acq_rel)) {
            while (!returnContextStack.empty()) {
                returnContextStack.pop();
            }
            ult::launchingOverlay.store(true, std::memory_order_release);
            tsl::setNextOverlay(OVERLAY_PATH+"ovlmenu.ovl");
            tsl::Overlay::get()->close();
        }

        // Bare `exit` command: return instantly to the packages menu.
        if (handleTriggerReturnToPackages(packagePath)) return true;
        
        // Fallback for lost navigations
        if (backKeyPressed) {
            if (!selectedPackage.empty()) {
                ult::launchingOverlay.store(true, std::memory_order_release);
                exitingUltrahand.store(true, release);
                tsl::setNextOverlay(OVERLAY_PATH+"ovlmenu.ovl");
                tsl::Overlay::get()->close();
                return true;
            }
    
            allowSlide.exchange(false, std::memory_order_acq_rel);
            unlockedSlide.exchange(false, std::memory_order_acq_rel);
            
            // Try return context first for any lost navigation scenarios
            if (tryReturnContext()) return true;
            
            // Fallback to normal navigation
            inSubPackageMenu = false;
            returningToPackage = true;
            lastMenu = "packageMenu";
            tsl::goBack();
            return true;
        }
        
        return false;
    };
};

bool triggerBootCommands = true;
bool inOverlay = false;
bool isComboReturnFrom = false;    // set when --comboReturnFrom was passed; gated on useLaunchRecall in loadInitialGui
bool isComboReturnPackage = false; // set when --comboReturnPackage was passed; gated on useLaunchRecall in loadInitialGui

// What the Overlays / Packages pages read from each overlay (.ovl header, NACP) and each
// package (package.ini header), kept between page builds so swapping pages doesn't open
// every file again. Main thread only. A few dozen short strings.
//  - Packages: valid within one fileInfoEpoch (dropped as soon as any command has run or
//    the overlay was hidden).
//  - Overlays: kept until the overlay is hidden, or a command names a path in or above the
//    overlays folder (overlayFilesEpoch). Running a package's commands leaves it alone, so
//    coming back to the Overlays page costs no look-ups. New and removed .ovl files are
//    still seen at once: the page lists the folder every time it is built.
//
// Between launches, overlays.cache keeps what getOverlayInfo() read from each overlay, with
// the file's size and FS timestamps (created + modified) at that time. An entry is used only
// while all three still match the file (size from one directory read, timestamps from one
// call per file, instead of opening and reading the .ovl); anything updated, replaced or
// copied over differs and is read again. Only successful reads are kept. When in doubt (no
// timestamps, the file missing from the directory read, an unreadable cache) the .ovl is
// read directly.
struct ListInfoCache {
    using OverlayInfo = std::tuple<Result, std::string, std::string, bool, bool>;
    u32 epoch = ~0u, overlayEpoch = ~0u;
    std::map<std::string, OverlayInfo> overlays;                                  // by file name
    std::map<std::string, std::pair<std::string, std::string>> packages;          // by folder: title, version
    std::map<std::string, bool> packageSupport;       // by folder: its ;system= allows this console

    struct DiskEntry { s64 size; u64 created, modified; std::string name, version; bool ultr, lny2; };
    std::map<std::string, DiskEntry> disk;            // overlays.cache, by file name
    bool diskLoaded = false, diskDirty = false;
    std::map<std::string, DiskEntry> dirSizes;        // this epoch's directory read, only .size is set
                                                      // (same type as disk to avoid another std::map instantiation)
    bool dirScanned = false, dirOk = false;
#if USING_LIVE_LOGGING_DIRECTIVE
    u32 statHits = 0, statReads = 0, statFallbacks = 0;   // startup page counts
#endif

    static std::string cachePath() { return CACHE_PATH + "overlays.cache"; }
    static bool fsOverlayDir(std::string& out) {      // "sdmc:/switch/.overlays/" -> "/switch/.overlays"
        if (OVERLAY_PATH.compare(0, 6, "sdmc:/") != 0) return false;
        out = OVERLAY_PATH.substr(5);
        while (out.size() > 1 && out.back() == '/') out.pop_back();
        return true;
    }
    // libnx sends FS paths as a fixed FS_MAX_PATH-byte buffer, so they must live in one
    // (a short std::string's heap block can end before that -> KernelError_InvalidMemoryState).
    static bool toFsPath(char (&dst)[FS_MAX_PATH], const std::string& path) {
        memset(dst, 0, sizeof(dst));
        if (path.size() >= sizeof(dst)) return false;
        memcpy(dst, path.data(), path.size());
        return true;
    }

    void sync() {
        const u32 now = fileInfoEpoch.load(std::memory_order_acquire);
        if (now != epoch) { packages.clear(); epoch = now; }
        const u32 ovl = overlayFilesEpoch.load(std::memory_order_acquire);
        if (ovl != overlayEpoch) { overlays.clear(); dirSizes.clear(); dirScanned = dirOk = false; overlayEpoch = ovl; }
    }

    void scanDir() {
        dirScanned = true; dirOk = false; dirSizes.clear();
        FsFileSystem* fs = fsdevGetDeviceFileSystem("sdmc");
        std::string dirPath;
        if (!fs || !fsOverlayDir(dirPath)) return;
        char fsPathBuf[FS_MAX_PATH];
        FsDir dir;
        if (!toFsPath(fsPathBuf, dirPath) ||
            R_FAILED(fsFsOpenDirectory(fs, fsPathBuf, FsDirOpenMode_ReadFiles, &dir))) return;
        constexpr s64 kBatch = 16;
        FsDirectoryEntry* entries = static_cast<FsDirectoryEntry*>(malloc(sizeof(FsDirectoryEntry) * kBatch));
        bool ok = entries != nullptr;
        while (ok) {
            s64 total = 0;
            if (R_FAILED(fsDirRead(&dir, &total, kBatch, entries))) { ok = false; break; }
            if (total <= 0) break;
            for (s64 i = 0; i < total; ++i) {
                if (entries[i].type != FsDirEntryType_File) continue;
                const char* name = entries[i].name;
                const void* nul = memchr(name, '\0', sizeof(entries[i].name));
                const size_t len = nul ? static_cast<size_t>(static_cast<const char*>(nul) - name) : sizeof(entries[i].name);
                dirSizes[std::string(name, len)].size = entries[i].file_size;
            }
        }
        free(entries);
        fsDirClose(&dir);
        dirOk = ok;
        if (!ok) dirSizes.clear();
    }

    void loadDisk() {
        diskLoaded = true;
        FILE* f = fopen(cachePath().c_str(), "rb");
        if (!f) return;
        setvbuf(f, nullptr, _IONBF, 0);
        std::vector<u8> buf;
        if (fseek(f, 0, SEEK_END) == 0) {
            const long n = ftell(f);
            if (n > 0 && n < (1 << 20)) {
                buf.resize(static_cast<size_t>(n));
                if (fseek(f, 0, SEEK_SET) != 0 || fread(buf.data(), 1, buf.size(), f) != buf.size()) buf.clear();
            }
        }
        fclose(f);
        // "UHOC", u32 version 1, u32 count, then per entry: str file, s64 size, u64 created,
        // u64 modified, u8 flags (1 = ULTR, 2 = LNY2), str name, str version (str = u16 len + bytes)
        // (Switch 2 uses version 3: flag 1 = ULTR or ULTR2, flag 2 = ULTR2)
        size_t pos = 0;
        bool ok = true;
        auto take = [&](void* dst, size_t n) { if (!ok || pos + n > buf.size()) { ok = false; return; } memcpy(dst, buf.data() + pos, n); pos += n; };
        auto takeStr = [&](std::string& out) { u16 len = 0; take(&len, 2); if (!ok || pos + len > buf.size()) { ok = false; return; } out.assign(reinterpret_cast<const char*>(buf.data() + pos), len); pos += len; };
        char magic[4] = {}; u32 version = 0, count = 0;
        take(magic, 4); take(&version, 4); take(&count, 4);
        ok = ok && memcmp(magic, "UHOC", 4) == 0 && version == kOverlayCacheVersion && count < 4096;
        std::map<std::string, DiskEntry> parsed;
        for (u32 i = 0; ok && i < count; ++i) {
            std::string file; DiskEntry e{}; u8 flags = 0;
            takeStr(file); take(&e.size, 8); take(&e.created, 8); take(&e.modified, 8); take(&flags, 1);
            takeStr(e.name); takeStr(e.version);
            e.ultr = flags & 1; e.lny2 = flags & 2;
            if (ok) parsed[std::move(file)] = std::move(e);
        }
        if (ok && pos == buf.size()) disk = std::move(parsed);   // all or nothing
    }

    // Writes overlays.cache if anything changed; drops entries for overlays that are gone.
    void saveDisk() {
        saveDiskNow();
        // The folder listing is only valid while a page is built. dirOk is reset with it,
        // otherwise a later build with every overlay already in memory would see an empty
        // listing and clear overlays.cache.
        dirSizes.clear(); dirScanned = dirOk = false;
    }
    void saveDiskNow() {
        if (!diskLoaded) return;
        if (dirOk) {
            for (auto it = disk.begin(); it != disk.end(); )
                if (dirSizes.count(it->first) == 0) { it = disk.erase(it); diskDirty = true; } else ++it;
        }
        if (!diskDirty) return;
        diskDirty = false;
        std::vector<u8> buf;
        auto put = [&](const void* src, size_t n) { const u8* p = static_cast<const u8*>(src); buf.insert(buf.end(), p, p + n); };
        auto putStr = [&](const std::string& str) { const u16 len = static_cast<u16>(std::min<size_t>(str.size(), 0xFFFF)); put(&len, 2); put(str.data(), len); };
        const u32 version = kOverlayCacheVersion, count = static_cast<u32>(disk.size());
        put("UHOC", 4); put(&version, 4); put(&count, 4);
        for (const auto& [file, e] : disk) {
            const u8 flags = (e.ultr ? 1 : 0) | (e.lny2 ? 2 : 0);
            putStr(file); put(&e.size, 8); put(&e.created, 8); put(&e.modified, 8); put(&flags, 1);
            putStr(e.name); putStr(e.version);
        }
        const std::string path = cachePath();
        FILE* f = fopen(path.c_str(), "wb");
        if (!f) return;
        bool ok = fwrite(buf.data(), 1, buf.size(), f) == buf.size();
        ok = (fclose(f) == 0) && ok;
        if (!ok) std::remove(path.c_str());                 // never leave a partial cache
    }

    OverlayInfo readOverlay(const std::string& fileName) {
        if (!dirScanned) scanDir();
        auto sz = dirSizes.find(fileName);
        FsFileSystem* fs = fsdevGetDeviceFileSystem("sdmc");
        std::string fsPath;
        FsTimeStampRaw ts{};
        Result tsRc = 0;
        char fsPathBuf[FS_MAX_PATH];
        if (!dirOk || sz == dirSizes.end() || !fs || !fsOverlayDir(fsPath) ||
            !toFsPath(fsPathBuf, fsPath + "/" + fileName) ||
            R_FAILED(tsRc = fsFsGetFileTimeStampRaw(fs, fsPathBuf, &ts)) || !ts.is_valid) {
        #if USING_LIVE_LOGGING_DIRECTIVE
            ++statFallbacks;
            if (ult::glassLog)
                ult::glass::live::log("overlay info: read directly %s (dir %s, in dir %d, timestamp rc 0x%x, valid %d)",
                                      fileName.c_str(), dirOk ? "ok" : "failed", sz != dirSizes.end() ? 1 : 0,
                                      (unsigned)tsRc, ts.is_valid);
        #endif
            return getOverlayInfo(OVERLAY_PATH + fileName);     // read directly, nothing cached
        }
        if (!diskLoaded) loadDisk();
        auto it = disk.find(fileName);
        if (it != disk.end() && it->second.size == sz->second.size &&
            it->second.created == ts.created && it->second.modified == ts.modified) {
        #if USING_LIVE_LOGGING_DIRECTIVE
            ++statHits;
        #endif
            const DiskEntry& e = it->second;
            return {ResultSuccess, e.name, e.version, e.ultr, e.lny2};
        }
    #if USING_LIVE_LOGGING_DIRECTIVE
        ++statReads;
    #endif
        OverlayInfo info = getOverlayInfo(OVERLAY_PATH + fileName);
        if (std::get<0>(info) == ResultSuccess) {
            disk[fileName] = DiskEntry{sz->second.size, ts.created, ts.modified,
                                       std::get<1>(info), std::get<2>(info), std::get<3>(info), std::get<4>(info)};
            diskDirty = true;
        } else if (it != disk.end()) {
            disk.erase(it); diskDirty = true;
        }
        return info;
    }

    const OverlayInfo& overlay(const std::string& fileName) {
        sync();
        auto it = overlays.find(fileName);
        if (it == overlays.end()) it = overlays.emplace(fileName, readOverlay(fileName)).first;
        return it->second;
    }
    const std::pair<std::string, std::string>& package(const std::string& packageName) {
        sync();
        auto it = packages.find(packageName);
        if (it == packages.end()) {
            const PackageHeader h = getPackageHeaderFromIni(PACKAGE_PATH + packageName + "/" + PACKAGE_FILENAME);
            packageSupport[packageName] = systemMatches(h.system);
            it = packages.emplace(packageName, std::make_pair(h.title, h.version)).first;
        }
        return it->second;
    }
    bool packageSupported(const std::string& packageName) {
        package(packageName);
        return packageSupport[packageName];
    }
};
static ListInfoCache listInfoCache;

// Runs a package's boot commands (its boot package's [boot] section) unless packages.ini turns
// them off for it (use_boot_package=false) or, opened straight in (selectedPackage), quick launch
// is on. A failure in them doesn't count as the package's own.
static void runPackageBootCommands(const std::string& packageFilePath, const std::string& packageIniName) {
    if (!isFile(packageFilePath + BOOT_PACKAGE_FILENAME)) return;
    if (!systemMatches(getPackageHeaderFromIni(packageFilePath + PACKAGE_FILENAME).system)) return;
    bool useBootPackage = true;
    {
        const auto packagesIniData = getParsedDataFromIniFile(PACKAGES_INI_FILEPATH);
        auto sectionIt = packagesIniData.find(packageIniName);
        if (sectionIt != packagesIniData.end()) {
            auto bootIt = sectionIt->second.find(USE_BOOT_PACKAGE_STR);
            useBootPackage = (bootIt == sectionIt->second.end()) || (bootIt->second != FALSE_STR);
            if (!selectedPackage.empty()) {
                auto quickIt = sectionIt->second.find(USE_QUICK_LAUNCH_STR);
                useBootPackage = useBootPackage && ((quickIt == sectionIt->second.end()) || (quickIt->second != TRUE_STR));
            }
        }
    }
    if (!useBootPackage) return;
    auto bootCommands = loadSpecificSectionFromIni(packageFilePath + BOOT_PACKAGE_FILENAME, "boot");
    if (!bootCommands.empty()) {
        const bool resetCommandSuccess = !commandSuccess.load(std::memory_order_acquire);
        interpretAndExecuteCommands(std::move(bootCommands), packageFilePath, "boot");
        resetPercentages();
        if (resetCommandSuccess) commandSuccess.store(false, release);
    }
}

/**
 * @brief The `MainMenu` class handles the main menu overlay functionality.
 *
 * This class manages the main menu overlay, allowing users to navigate and access various submenus.
 * It provides functions for creating, updating, and navigating the main menu, as well as handling user interactions related to menu navigation.
 */
class MainMenu : public tsl::Gui {
private:
    std::string packageIniPath = PACKAGE_PATH + PACKAGE_FILENAME;
    std::string packageConfigIniPath = PACKAGE_PATH + CONFIG_FILENAME;
    std::string menuMode, fullPath, optionName, priority, starred, hide;
    bool useDefaultMenu = false;
    bool useOverlayLaunchArgs = false;
    std::string hiddenMenuMode, dropdownSection;
    bool hiddenPage = false;   // this is a Hidden list
    bool singlePage = false;   // one page: Single Page, or nothing for the packages page (createUI)
    std::vector<std::pair<std::string, bool>> listNames;   // the overlay / package items and Hidden tabs in order (true: overlays)

    // The settings key on listNames[index]: the items to land on if it's gone on the way back
    void setSettingsReturnFallbacks(size_t index) {
        settingsReturnFallbacks.clear();
        settingsReturnFallbacks.push_back(listNames[index].first);
        const bool overlays = listNames[index].second;
        if (index > 0 && listNames[index - 1].second == overlays)
            settingsReturnFallbacks.push_back(listNames[index - 1].first);
        if (index + 1 < listNames.size() && listNames[index + 1].second == overlays)
            settingsReturnFallbacks.push_back(listNames[index + 1].first);
        std::string hiddenTab = hiddenTabName(overlays);
        if (settingsReturnFallbacks.size() == 1 || settingsReturnFallbacks.back() != hiddenTab)
            settingsReturnFallbacks.push_back(std::move(hiddenTab));
    }

    // Lands on the item ([0]) if it's still listed, found by its "?id" tag (its name or star may
    // have changed), else on the first fallback that's listed; neither: the jump as set
    void applyJumpFallbacks() {
        const std::string* target = nullptr;
        const std::string& self = jumpItemFallbacks.front();
        const size_t tag = self.find('?');
        if (tag != std::string::npos) {
            for (const auto& item : listNames) {
                const size_t itemTag = item.first.find('?');
                if (itemTag != std::string::npos &&
                    item.first.compare(itemTag, std::string::npos, self, tag, std::string::npos) == 0) {
                    target = &item.first;
                    break;
                }
            }
        }
        for (size_t i = 1; !target && i < jumpItemFallbacks.size(); ++i) {
            for (const auto& item : listNames) {
                if (item.first == jumpItemFallbacks[i]) { target = &item.first; break; }
            }
        }
        if (target) {
            jumpItemName = *target;
            jumpItemValue.clear();
            jumpItemExactMatch.store(true, std::memory_order_release);
        }
        jumpItemFallbacks.clear();
    }


public:
    // Scroll memory: one place each for Overlays, Packages and their Hidden lists
    // (hiddenPage, since going back clears hiddenMenuMode before the swap)
    size_t pageKey() const override { return pageKeyOf(menuMode, dropdownSection) ^ hiddenPage; }
    bool logoActive() const override { return dropdownSection.empty(); }   // the overlays / packages lists only

    /**
     * @brief Constructs a `MainMenu` instance.
     *
     * Initializes a new instance of the `MainMenu` class with the necessary parameters.
     */
    MainMenu(const std::string& hiddenMenuMode = {}, const std::string& sectionName = {}) : hiddenMenuMode(hiddenMenuMode), dropdownSection(sectionName) {
        //std::lock_guard<std::mutex> lock(transitionMutex);

        {
            if (skipJumpReset.exchange(false, std::memory_order_acq_rel)) {
                return;
            }
            jumpItemName = std::move(returnJumpItemName);
            jumpItemValue = std::move(returnJumpItemValue);
            jumpItemExactMatch.store(false, release);
        }
        settingsInitialized.store(true, release);
    }
    /**
     * @brief Destroys the `MainMenu` instance.
     *
     * Cleans up any resources associated with the `MainMenu` instance.
     */
    ~MainMenu() {
        //std::lock_guard<std::mutex> lock(transitionMutex);
        dropResultFooterRestore(this); // before the base Gui destructor frees this page's items
    }
    
    /**
     * @brief Creates the graphical user interface (GUI) for the main menu overlay.
     *
     * This function initializes and sets up the GUI elements for the main menu overlay,
     * allowing users to navigate and access various submenus.
     *
     * @return A pointer to the GUI element representing the main menu overlay.
     */
    virtual tsl::elm::Element* createUI() override {
        //std::lock_guard<std::mutex> lock(transitionMutex);
    
        // Handle hidden mode flags
        {
            auto iniData = getParsedDataFromIniFile(ULTRAHAND_CONFIG_INI_PATH);
            auto& ultrahandSection = iniData[ULTRAHAND_PROJECT_NAME];
            bool needsUpdate = false;
            
            auto overlayIt = ultrahandSection.find(IN_HIDDEN_OVERLAY_STR);
            if (overlayIt != ultrahandSection.end() && overlayIt->second == TRUE_STR) {
                inMainMenu.store(false, std::memory_order_release);
                inHiddenMode.store(true, std::memory_order_release);
                hiddenMenuMode = OVERLAYS_STR;
                skipJumpReset.store(true, release);
                ultrahandSection[IN_HIDDEN_OVERLAY_STR] = FALSE_STR;
                needsUpdate = true;
            } else {
                auto packageIt = ultrahandSection.find(IN_HIDDEN_PACKAGE_STR);
                if (packageIt != ultrahandSection.end() && packageIt->second == TRUE_STR) {
                    inMainMenu.store(false, std::memory_order_release);
                    inHiddenMode.store(true, std::memory_order_release);
                    hiddenMenuMode = PACKAGES_STR;
                    skipJumpReset.store(true, release);
                    ultrahandSection[IN_HIDDEN_PACKAGE_STR] = FALSE_STR;
                    needsUpdate = true;
                }
            }
            
            if (needsUpdate) {
                saveIniFileData(ULTRAHAND_CONFIG_INI_PATH, iniData);
            }
        }
    
        STARTUP_MARK("start-up checks + page ini");

        if (!inHiddenMode.load(std::memory_order_acquire) && dropdownSection.empty())
            inMainMenu.store(true, std::memory_order_release);
        else
            inMainMenu.store(false, std::memory_order_release);
        
        lastMenuMode = hiddenMenuMode;
        hiddenPage = !hiddenMenuMode.empty();
        
        // Single Page shows the first page, but a return lands on its item's page (page switching
        // stays off): back from an overlay -> the overlays; a launched / restored package already
        // picked its page (singlePageReturn); back from a package -> toPackages below
        static bool hasInitialized = false;
        if (!hasInitialized) {
            if (!singlePageReturn) {
                if (useSinglePage && (isComboReturnFrom ||
                    (!lastOverlayFilename.empty() && lastOverlayFilename != "ovlmenu.ovl"))) {
                    currentMenu = OVERLAYS_STR;
                } else if (!inOverlay) {
                    currentMenu = usePageSwap ? PACKAGES_STR : OVERLAYS_STR;
                }
            }
            hasInitialized = true;
        }

        if (toPackages) {
            setUltrahandConfig("to_packages", FALSE_STR);
            toPackages = false;
            currentMenu = useInlinePackages ? OVERLAYS_STR : PACKAGES_STR;   // inline: they're with the overlays
        }
    
        menuMode = !hiddenMenuMode.empty() ? hiddenMenuMode : currentMenu;

        createRootPackage();   // before the check below, which hides the packages page without it

        // The main lists: one page also when the packages page would have nothing on it (an empty
        // root package, and inline or no package listed), and that page isn't shown
        singlePage = useSinglePage;
        if (!singlePage && !inHiddenMode.load(std::memory_order_acquire) && hiddenMenuMode.empty() &&
            dropdownSection.empty() && !packagesPageHasContent()) {
            singlePage = true;
            if (menuMode == PACKAGES_STR) menuMode = currentMenu = OVERLAYS_STR;
        }
        
        auto* list = new tsl::elm::List();
        bool noClickableItems = false;
        
        if (menuMode == OVERLAYS_STR) {
            // Inline Packages: the packages under the overlays (not in hidden mode or a dropdown).
            // An empty section isn't drawn; with nothing at all (hidden included), the empty page.
            const bool inlinePackages = useInlinePackages && !inHiddenMode.load(std::memory_order_acquire) &&
                                        dropdownSection.empty();
            const bool skipEmptyOverlays = inlinePackages && hasInstalledPackages();
            noClickableItems = createOverlaysMenu(list, skipEmptyOverlays);
            if (inlinePackages) {
                if (addPackagesList(list)) {
                    noClickableItems = false;
                } else if (skipEmptyOverlays && noClickableItems) {
                    addListHeader(list, true);
                    addSelectionIsEmptyDrawer(list);
                }
            }
            STARTUP_MARK("overlay list");
        } else if (menuMode == PACKAGES_STR) {
            noClickableItems = createPackagesMenu(list);
            STARTUP_MARK("package list");
        }
    
        // The packages page's footer name: "Controls" when it holds only the root package's commands
        // (inline, or no package listed: none installed, or all hidden with Show Hidden off)
        packagesPageIsControls.store(useInlinePackages || !packagesListed(), std::memory_order_relaxed);
        auto* rootFrame = new tsl::elm::OverlayFrame(CAPITAL_ULTRAHAND_PROJECT_NAME, versionLabel, noClickableItems, singlePage ? "" : menuMode+hiddenMenuMode+dropdownSection, "", "", "");
        STARTUP_MARK("frame + wallpaper");
    #if USING_LIVE_LOGGING_DIRECTIVE
        {
            static bool logged = false;     // once: the startup page
            if (!logged && menuMode == OVERLAYS_STR) {
                logged = true;
                if (ult::glassLog)
                    ult::glass::live::log("overlay info: %u from cache, %u read (cached now), %u read directly",
                                          listInfoCache.statHits, listInfoCache.statReads, listInfoCache.statFallbacks);
            }
        }
    #endif
        
        if (!jumpItemFallbacks.empty()) applyJumpFallbacks();
        list->jumpToItem(jumpItemName, jumpItemValue, jumpItemExactMatch.load(acquire));
        
        rootFrame->setContent(list);
        return rootFrame;
    }
    
        
    // The Hidden item's text, tagged with its list (the tag isn't drawn) so the cursor and page
    // memory tell the overlays' from the packages' (both on one page with Inline Packages)
    static std::string hiddenTabName(bool overlays) {
        return HIDDEN + (overlays ? "?overlays" : "?packages");
    }

    // The "Hidden" item at the end of the overlays / packages list: opens that list's hidden items.
    static void addHiddenTab(tsl::elm::List* list, bool overlays) {
        tsl::elm::ListItem* listItem = new tsl::elm::ListItem(hiddenTabName(overlays), DROPDOWN_SYMBOL);
        listItem->setClickListener([overlays](uint64_t keys) {
            if (runningInterpreter.load(std::memory_order_acquire)) return false;
            if (simulatedMenu.load(std::memory_order_acquire)) {
                keys |= SYSTEM_SETTINGS_KEY;
            }

            if ((keys & KEY_A && !(keys & ~KEY_A & ALL_KEYS_MASK))) {
                if (overlays) {
                    jumpItemName.clear();
                    jumpItemValue.clear();
                    jumpItemExactMatch.store(true, std::memory_order_release);
                }
                inMainMenu.store(false, std::memory_order_release);
                inHiddenMode.store(true, std::memory_order_release);
                tsl::changeTo<MainMenu>(overlays ? OVERLAYS_STR : PACKAGES_STR);
                return true;
            } else if (keys & SYSTEM_SETTINGS_KEY && !(keys & ~SYSTEM_SETTINGS_KEY & ALL_KEYS_MASK)) {
                returnJumpItemName.clear();
                returnJumpItemValue = DROPDOWN_SYMBOL;
                return true;
            }
            return false;
        });
        list->addItem(listItem);
    }

    // "Overlays / Packages (or Hidden ...)  |  Settings  |  Favorite"
    static void addListHeader(tsl::elm::List* list, bool overlays) {
        const bool hidden = inHiddenMode.load(std::memory_order_acquire);
        std::string text = overlays ? (hidden ? HIDDEN_OVERLAYS : OVERLAYS) : (hidden ? HIDDEN_PACKAGES : PACKAGES);
        text += ' ';
        text += DIVIDER_SYMBOL;
        text += " \uE0E3 ";
        text += SETTINGS;
        text += ' ';
        text += DIVIDER_SYMBOL;
        text += " \uE0E2 ";
        text += FAVORITE;
        addHeader(list, text);
    }

    // skipIfEmpty (Inline Packages): nothing drawn when there's no overlay to list (the caller adds
    // the header and the empty-page drawer if there's no package either)
    bool createOverlaysMenu(tsl::elm::List* list, bool skipIfEmpty = false) {
        inOverlaysPage.store(true, std::memory_order_release);
        inPackagesPage.store(false, std::memory_order_release);
        readListTranslations();
    
        bool noClickableItems = false;

        std::vector<std::string> overlayFiles = getFilesListByWildcards(OVERLAY_PATH+"*.ovl");
        
        if (!isFile(OVERLAYS_INI_FILEPATH)) {
            FILE* createFile = fopen(OVERLAYS_INI_FILEPATH.c_str(), "w");
            if (createFile) fclose(createFile);
        }
    
        if (overlayFiles.empty()) {
            if (!skipIfEmpty) addListHeader(list, true);
            return true;
        }
    
        std::set<std::string> overlaySet;
        bool drawHiddenTab = false;
        
        // Scope to immediately free INI data after processing
        {
            auto overlaysIniData = getParsedDataFromIniFile(OVERLAYS_INI_FILEPATH);
            bool overlaysNeedsUpdate = false;
            bool foundOvlmenu = false;
    
            // Filter in one pass, remove ovlmenu and dot files
            overlayFiles.erase(
                std::remove_if(overlayFiles.begin(), overlayFiles.end(),
                    [&foundOvlmenu](const std::string& file) {
                        const std::string fileName = getNameFromPath(file);
                        if (!foundOvlmenu && fileName == "ovlmenu.ovl") {
                            foundOvlmenu = true;
                            return true;
                        }
                        return fileName.front() == '.';
                    }),
                overlayFiles.end()
            );
    
            // Pre-allocate string buffers to avoid repeated allocations
            std::string overlayFileName, overlayEntryKey;
            overlayFileName.reserve(64);
            overlayEntryKey.reserve(256);
    
            for (auto& overlayFile : overlayFiles) {
                overlayFileName = getNameFromPath(overlayFile);
                overlayFile.clear(); // Free memory immediately
                
                auto it = overlaysIniData.find(overlayFileName);
                if (it == overlaysIniData.end()) {
                    const auto& [result, overlayName, overlayVersion, usingLibUltrahand, supportsAMS110] = listInfoCache.overlay(overlayFileName);
                    if (result != ResultSuccess) continue;
    
                    auto& overlaySection = overlaysIniData[overlayFileName];
                    overlaySection[PRIORITY_STR] = "20";
                    overlaySection[STAR_STR] = FALSE_STR;
                    overlaySection[HIDE_STR] = FALSE_STR;
                    overlaySection[USE_LAUNCH_ARGS_STR] = FALSE_STR;
                    overlaySection[LAUNCH_ARGS_STR].clear();
                    overlaysNeedsUpdate = true;
    
                    // Build entry key with single allocation
                    const std::string& assignedName = listName(overlayTranslations, overlayName);
                    overlayEntryKey = "0020" + assignedName + ':' + assignedName + ':' + 
                                      overlayVersion + ':' + overlayFileName + ':' + 
                                      (usingLibUltrahand ? '1' : '0') + ':' + 
                                      (supportsAMS110 ? '1' : '0') + ":0";
                    overlaySet.emplace(std::move(overlayEntryKey));
                } else {
                    const std::string& hide = getValueOrDefault(it->second, HIDE_STR, FALSE_STR);
                    const bool isHidden = (hide == TRUE_STR);
                    
                    if (isHidden) {
                        if (!hideUnsupported || !requiresLNY2 || 
                            overlaySupported(OVERLAY_PATH + overlayFileName) || 
                            (forceSupportAllowed && getValueOrDefault(it->second, "force_support", FALSE_STR) == TRUE_STR)) {
                            drawHiddenTab = true;
                        }
                    }
                    
                    if (inHiddenMode.load(std::memory_order_acquire) == isHidden) {
                        const auto& [result, overlayName, overlayVersion, usingLibUltrahand, supportsAMS110] = listInfoCache.overlay(overlayFileName);
                        if (result != ResultSuccess) continue;
                        
                        const std::string& priority = (it->second.find(PRIORITY_STR) != it->second.end()) ? formatPriorityString(it->second[PRIORITY_STR]) : "0020";
                        const std::string& starred = getValueOrDefault(it->second, STAR_STR, FALSE_STR);
                        const std::string& assignedName = listName(overlayTranslations, overlayName);
                        const std::string& assignedVersion = overlayVersion;
                        const bool forceAMS110Support = forceSupportAllowed &&
                            getValueOrDefault(it->second, "force_support", FALSE_STR) == TRUE_STR;
    
                        // Build entry key with single allocation
                        overlayEntryKey = (starred == TRUE_STR ? "-1:" : "") + priority + assignedName + ':' + 
                                          assignedName + ':' + assignedVersion + ':' + overlayFileName + ':' + 
                                          (usingLibUltrahand ? '1' : '0') + ':' + 
                                          (supportsAMS110 ? '1' : '0') + ':' + 
                                          (forceAMS110Support ? '1' : '0');
                        overlaySet.emplace(std::move(overlayEntryKey));
                    }
                }
            }
            
            if (overlaysNeedsUpdate) {
                saveIniFileData(OVERLAYS_INI_FILEPATH, overlaysIniData);
            }
            listInfoCache.saveDisk();
            STARTUP_MARK("overlay info (cache)");
        } // overlaysIniData freed here
        
        overlayFiles.clear();
        overlayFiles.shrink_to_fit();
        
        const bool showHiddenTab = drawHiddenTab && !inHiddenMode.load(std::memory_order_acquire) && !hideHidden;
        if (overlaySet.empty()) {
            // Only hidden overlays: the header and the Hidden tab, no empty-page drawer
            if (!skipIfEmpty || showHiddenTab) addListHeader(list, true);
            if (!skipIfEmpty && !showHiddenTab) addSelectionIsEmptyDrawer(list);
            noClickableItems = !showHiddenTab;
        } else {
            addListHeader(list, true);
            // Pre-allocate string buffers for parsing loop
            std::string overlayFileName, overlayName, overlayVersion, newOverlayName, displayVersion;
            overlayFileName.reserve(64);
            overlayName.reserve(128);
            overlayVersion.reserve(64);
            newOverlayName.reserve(192);
            displayVersion.reserve(64);
            

            // Helper to build return name for overlays (defined before listItem)


            // Process overlay set and add to list
            for (const auto& taintedOverlayFileName : overlaySet) {
                overlayFileName.clear();
                overlayName.clear();
                overlayVersion.clear();
                const bool overlayStarred = (taintedOverlayFileName.compare(0, 3, "-1:") == 0);
                bool usingLibUltrahand = false;
                bool supportsAMS110 = false;
                bool forceAMS110Support = false;
                
                // Parse from the end - optimized with fewer branches
                const size_t len = taintedOverlayFileName.size();
                size_t pos = len;
                size_t positions[6];
                size_t count = 0;
                
                // Unrolled loop for better performance on ARMv8-A
                while (pos > 0 && count < 6) {
                    pos = taintedOverlayFileName.rfind(':', pos - 1);
                    if (pos == std::string::npos) break;
                    positions[count++] = pos;
                }
                
                if (count == 6) {
                    // Direct character access instead of substr for single chars
                    forceAMS110Support = (taintedOverlayFileName[positions[0] + 1] == '1');
                    supportsAMS110 = (taintedOverlayFileName[positions[1] + 1] == '1');
                    usingLibUltrahand = (taintedOverlayFileName[positions[2] + 1] == '1');
                    overlayFileName.assign(taintedOverlayFileName, positions[3] + 1, positions[2] - positions[3] - 1);
                    overlayVersion.assign(taintedOverlayFileName, positions[4] + 1, positions[3] - positions[4] - 1);
                    overlayName.assign(taintedOverlayFileName, positions[5] + 1, positions[4] - positions[5] - 1);
                }
    
                const bool requiresAMS110Handling = (requiresLNY2 && !supportsAMS110 && !forceAMS110Support);
                if (hideUnsupported && requiresAMS110Handling)
                    continue;
    
                // (the file is known to exist: it came from this build's directory listing and
                // its header was read)
                const std::string overlayFile = OVERLAY_PATH + overlayFileName;
                
                newOverlayName = listItemText(overlayStarred, overlayName, overlayFileName);
                
                const bool newStarred = !overlayStarred;
                
                tsl::elm::ListItem* listItem = new tsl::elm::SilentListItem(newOverlayName, "");
                listItem->enableShortHoldKey();
                listItem->enableLongHoldKey();
                
                if (!hideOverlayVersions) {
                    displayVersion = getFirstLongEntry(overlayVersion);
                    if (cleanVersionLabels) displayVersion = cleanVersionLabel(displayVersion);
                    listItem->setValue(displayVersion, true);
                    listItem->setBaseValueColor(usingLibUltrahand ? (useLibultrahandVersions ? tsl::ultOverlayVersionTextColor : tsl::overlayVersionTextColor) : tsl::overlayVersionTextColor);
                }
                listItem->setBaseTextColor(requiresAMS110Handling ? tsl::warningTextColor : usingLibUltrahand ? (useLibultrahandTitles ? tsl::ultOverlayTextColor : tsl::overlayTextColor) : tsl::overlayTextColor);
                
                if (overlayFileName == lastOverlayFilename) {
                    lastOverlayFilename.clear();
                    jumpItemName = newOverlayName;
                    jumpItemValue = hideOverlayVersions ? "" : displayVersion;
                    jumpItemExactMatch.store(true, std::memory_order_release);
                } else if (!comboReturnOverlayFilename.empty() &&
                           overlayFileName == comboReturnOverlayFilename) {
                    // Combo return: user hit the combo while inside this overlay (any mode).
                    // Position the cursor on this overlay's list item so they land back on
                    // it when the overlay menu opens.  Consumed here so it cannot misfire
                    // on subsequent menu builds.
                    comboReturnOverlayFilename.clear();
                    comboReturnOverlayMode.clear();
                    jumpItemName = newOverlayName;
                    jumpItemValue = hideOverlayVersions ? "" : displayVersion;
                    jumpItemExactMatch.store(true, std::memory_order_release);
                }
                                
                const size_t listIndex = listNames.size();
                listNames.emplace_back(newOverlayName, true);
                listItem->setClickListener([this, listIndex, overlayFile, newStarred, overlayFileName, overlayName, overlayVersion, displayVersion, requiresAMS110Handling, supportsAMS110](s64 keys) {
                    if (runningInterpreter.load(std::memory_order_acquire)) return false;
                    
                    if (simulatedMenu.load(std::memory_order_acquire)) {
                        keys |= SYSTEM_SETTINGS_KEY;
                    }
                    
                    // Check for single key press (no other keys)
                    const s64 cleanKeys = keys & ALL_KEYS_MASK;
                    
                    if (keys & KEY_A && cleanKeys == KEY_A && !(keys & ~KEY_A & ALL_KEYS_MASK)) {
                        if (!requiresAMS110Handling) {
                            disableSound.store(true, std::memory_order_release);
                            disableHaptics.store(true, std::memory_order_release);
                            
                            std::string useOverlayLaunchArgs, overlayLaunchArgs;
                            {
                                auto overlaysIniData = getParsedDataFromIniFile(OVERLAYS_INI_FILEPATH);
                                auto sectionIt = overlaysIniData.find(overlayFileName);
                                if (sectionIt != overlaysIniData.end()) {
                                    auto useArgsIt = sectionIt->second.find(USE_LAUNCH_ARGS_STR);
                                    if (useArgsIt != sectionIt->second.end()) useOverlayLaunchArgs = useArgsIt->second;
                                    auto argsIt = sectionIt->second.find(LAUNCH_ARGS_STR);
                                    if (argsIt != sectionIt->second.end()) overlayLaunchArgs = argsIt->second;
                                }
                                removeQuotes(overlayLaunchArgs);
                            }
                            
                            {
                                auto iniData = getParsedDataFromIniFile(ULTRAHAND_CONFIG_INI_PATH);
                                auto& ultrahandSection = iniData[ULTRAHAND_PROJECT_NAME];
                                if (inHiddenMode.load(std::memory_order_acquire)) ultrahandSection[IN_HIDDEN_OVERLAY_STR] = TRUE_STR;
                                ultrahandSection[IN_OVERLAY_STR] = TRUE_STR;
                                saveIniFileData(ULTRAHAND_CONFIG_INI_PATH, iniData);
                            }
                            
                            launchComboHasTriggered.store(true, std::memory_order_acquire);
                            ult::launchingOverlay.store(true, std::memory_order_release);
                            if (useOverlayLaunchArgs == TRUE_STR) tsl::setNextOverlay(overlayFile, overlayLaunchArgs);
                            else tsl::setNextOverlay(overlayFile);
                            
                            tsl::Overlay::get()->close(true);
                            return true;
                        
                        } else {
                            if (tsl::notification) {
                            #ifdef __SWITCH2__
                                tsl::notification->showNow(ult::NOTIFY_HEADER+SWITCH2_INCOMPATIBLE, 22);
                            #else
                                tsl::notification->showNow(ult::NOTIFY_HEADER+INCOMPATIBLE_WARNING, 22);
                            #endif
                            }
                            
                            return true;
                        }
                    }
                    
                    if (keys & STAR_KEY && cleanKeys == STAR_KEY && !(keys & ~STAR_KEY & ALL_KEYS_MASK)) {
                        if (!overlayFile.empty()) {
                            setIniFileValue(OVERLAYS_INI_FILEPATH, overlayFileName, STAR_STR, newStarred ? TRUE_STR : FALSE_STR);
                        }
                        
                        skipJumpReset.store(true, std::memory_order_release);
                        jumpItemName = listItemText(newStarred, overlayName, overlayFileName);
                        jumpItemValue = hideOverlayVersions ? "" : displayVersion;
                        jumpItemExactMatch.store(true, std::memory_order_release);

                        
                        finishStarAction();
                        return true;
                    }
                    
                    if (keys & SETTINGS_KEY && cleanKeys == SETTINGS_KEY && !(keys & ~SETTINGS_KEY & ALL_KEYS_MASK)) {
                        prepareSettingsNavigation();
                        setSettingsReturnFallbacks(listIndex);
                        returnJumpItemName = listItemText(!newStarred, overlayName, overlayFileName);
                        returnJumpItemValue = hideOverlayVersions ? "" : displayVersion;
                        //tsl::shiftItemFocus(listItem);
                        tsl::changeTo<SettingsMenu>(overlayFileName, OVERLAY_STR, overlayName, overlayVersion, "", !supportsAMS110);
                        triggerSettingsFeedback();
                        return true;
                    }
                    
                    if (keys & SYSTEM_SETTINGS_KEY && cleanKeys == SYSTEM_SETTINGS_KEY && !(keys & ~SYSTEM_SETTINGS_KEY & ALL_KEYS_MASK)) {
                        returnJumpItemName = listItemText(!newStarred, overlayName, overlayFileName);
                        returnJumpItemValue = hideOverlayVersions ? "" : displayVersion;
                        return true;
                    }
                    
                    return false;
                });

                if (requiresAMS110Handling) {
                    listItem->isLocked = true;
                }
                listItem->disableClickAnimation();
                list->addItem(listItem);
            }
            
            overlaySet.clear();
        }
        
        if (showHiddenTab) {
            addHiddenTab(list, true);
            listNames.emplace_back(hiddenTabName(true), true);
        }

        return noClickableItems;
    }
    
    // Writes the default root package when there is no package.ini (an empty one is left as it is)
    void createRootPackage() {
        if (!isFile(PACKAGE_PATH + PACKAGE_FILENAME)) {
            deleteFileOrDirectory(PACKAGE_PATH + CONFIG_FILENAME);

            FILE* packageFileOut = fopen((PACKAGE_PATH + PACKAGE_FILENAME).c_str(), "w");
            if (packageFileOut) {
                // Names with icons in front ("\uE040  Shutdown") are still translated: applyLangReplacements
                // matches past them. Only written when there is no package.ini; updating removes one left
                // exactly as a release from 2.1.0 to 2.6.5 wrote it (update.ini, by its CRC32), so this
                // replaces it.
                constexpr const char packageContent[] =
                    "[Controls]\n[  Sleep Mode]\nhibernate\nexit\n\n"
                    "[  Shutdown - ]\n;hold=true\nshutdown\n\n"
#ifdef __SWITCH2__   // no hekate or payloads on Switch 2: only a plain reboot
                    "[  Reboot - ]\n;hold=true\nreboot\n\n"
#else
                    "[*  Reboot To]\n[*Boot Entry]\nini_file_source /bootloader/hekate_ipl.ini\nfilter config\nreboot boot '{ini_file_source(*)}'\n"
                    "[*INI Entry]\nini_file_source /bootloader/ini/*.ini\nfilter config\nreboot ini '{ini_file_source(*)}'\n"
                    "[gap]\n;mode=table\n;background=false\n;gap=20\n"
                    "[∵  hekate]\nreboot HEKATE\n[  hekate UMS]\nreboot UMS\n[  Reboot]\nreboot\n\n"
                    "[Controls]\n"   // (ends Reboot To's page)
#endif
                    "[Brightness]\n;mode=trackbar\n;device_state=handheld\n;units=%\n;icon={BRIGHTNESS}\n;show_label=false\n;on_every_tick=true\n;value={backlight}\nbacklight {value}\n\n"
                    "[Volume]\n;mode=trackbar\n;device_state=handheld\n;units=%\n;icon={VOLUME}\n;show_label=false\n;on_every_tick=true\n;value={volume}\nvolume {value}\n\n"
                    "[Airplane Mode]\n;mode=toggle\n;toggle_state_condition=matching_val {airplane_state} on\non:\nairplane on\noff:\nairplane off\n";
                fwrite(packageContent, sizeof(packageContent) - 1, 1, packageFileOut);
                fclose(packageFileOut);
            }
        }
    }

    bool createPackagesMenu(tsl::elm::List* list) {
        if (triggerBootCommands) {
            // Load and execute "initial_boot" commands if they exist
            executeIniCommands(PACKAGE_PATH + BOOT_PACKAGE_FILENAME, "boot");
            triggerBootCommands = false;
        }
    
        inOverlaysPage.store(false, std::memory_order_release);
        inPackagesPage.store(true, std::memory_order_release);
    
        bool noClickableItems = false;
    
        // The packages list here, unless Inline Packages puts it on the overlays page (hidden
        // packages always here); the root package's commands below it, or above with Root
        // Package First (not while inline: then they are this page's only content)
        const bool showList = !useInlinePackages || inHiddenMode.load(std::memory_order_acquire);
        const bool rootFirst = useRootPackageFirst && !useInlinePackages;
        if (rootFirst) noClickableItems = addRootPackage(list);
        if (showList) addPackagesList(list);
        if (!rootFirst) noClickableItems = addRootPackage(list);
        if (!inHiddenMode.load(std::memory_order_acquire) && !hideUserGuide && dropdownSection.empty())
            addHelpInfo(list);

        return noClickableItems;
    }

    // The packages list (packages.ini order, the hidden tab): the packages page, or the overlays
    // page with Inline Packages. True when a package or the Hidden tab was listed.
    bool addPackagesList(tsl::elm::List* list) {
        bool anyPackage = false;
        if (dropdownSection.empty()) {
            readListTranslations();
            const std::vector<std::string>& subdirectories = packageFolders();   // (folder and packages.ini made too)
    
            std::set<std::string> packageSet;
            bool drawHiddenTab = false;
            
            // Scope to immediately free INI data
            {
                auto packagesIniData = getParsedDataFromIniFile(PACKAGES_INI_FILEPATH);
    
                bool packagesNeedsUpdate = false;
    
                for (const auto& packageName : subdirectories) {
                    auto packageIt = packagesIniData.find(packageName);
                    if (packageIt == packagesIniData.end()) {
                        const auto& [headerTitle, headerVersion] = listInfoCache.package(packageName);

                        auto& packageSection = packagesIniData[packageName];
                        packageSection[PRIORITY_STR] = "20";
                        packageSection[STAR_STR] = FALSE_STR;
                        packageSection[HIDE_STR] = FALSE_STR;
                        packageSection[USE_BOOT_PACKAGE_STR] = TRUE_STR;
                        packageSection[USE_EXIT_PACKAGE_STR] = TRUE_STR;
                        packageSection[USE_QUICK_LAUNCH_STR] = FALSE_STR;
                        packagesNeedsUpdate = true;
                
                        const std::string& assignedName = listName(rootTranslations, headerTitle.empty() ? packageName : headerTitle);
                        std::string entry;
                        entry.reserve(128);
                        entry = "0020:";
                        entry += assignedName;
                        entry += ":";
                        entry += headerVersion;
                        entry += ":";
                        entry += packageName;
                        packageSet.emplace(std::move(entry));
                    } else {
                        const std::string hide = (packageIt->second.find(HIDE_STR) != packageIt->second.end()) ? packageIt->second[HIDE_STR] : FALSE_STR;
                        if (hide == TRUE_STR) drawHiddenTab = true;
                        
                        if (inHiddenMode.load(std::memory_order_acquire) == (hide == TRUE_STR)) {
                            const auto& [headerTitle, headerVersion] = listInfoCache.package(packageName);
                            
                            const std::string priority = (packageIt->second.find(PRIORITY_STR) != packageIt->second.end()) ? formatPriorityString(packageIt->second[PRIORITY_STR]) : "0020";
                            const std::string starred = (packageIt->second.find(STAR_STR) != packageIt->second.end()) ? packageIt->second[STAR_STR] : FALSE_STR;
                            const std::string& assignedName = listName(rootTranslations, headerTitle.empty() ? packageName : headerTitle);
                            const std::string& assignedVersion = headerVersion;
                            
                            std::string entry;
                            entry.reserve(128);
                            if (starred == TRUE_STR) {
                                entry = "-1:";
                            }
                            entry += priority;
                            entry += ":";
                            entry += assignedName;
                            entry += ":";
                            entry += assignedVersion;
                            entry += ":";
                            entry += packageName;
                            packageSet.emplace(std::move(entry));
                        }
                    }
                }
    
                if (packagesNeedsUpdate) {
                    saveIniFileData(PACKAGES_INI_FILEPATH, packagesIniData);
                }
            } // packagesIniData freed here
            
            std::string packageName, packageVersion, newPackageName;
    
            // Helper to build return name (defined before listItem)


            bool firstItem = true;
            for (const auto& taintedPackageName : packageSet) {
                // (the name is the text after the last ':')
                const bool packageUnsupported = !listInfoCache.packageSupported(taintedPackageName.substr(taintedPackageName.rfind(':') + 1));
                if (hideUnsupported && packageUnsupported)
                    continue;

                if (firstItem) {
                    addListHeader(list, false);
                    firstItem = false;
                    anyPackage = true;
                }
                
                packageName.clear();
                packageVersion.clear();
                newPackageName.clear();
                const bool packageStarred = (taintedPackageName.compare(0, 3, "-1:") == 0);
                const size_t offset = packageStarred ? 3 : 0;
                
                // Parse from the end more efficiently
                size_t pos = taintedPackageName.size();
                size_t count = 0;
                size_t positions[3];
                
                while (pos > offset && count < 3) {
                    pos = taintedPackageName.rfind(':', pos - 1);
                    if (pos == std::string::npos || pos < offset) break;
                    positions[count++] = pos;
                }
                
                if (count == 3) {
                    packageName = taintedPackageName.substr(positions[0] + 1);
                    packageVersion = taintedPackageName.substr(positions[1] + 1, positions[0] - positions[1] - 1);
                    newPackageName = taintedPackageName.substr(positions[2] + 1, positions[1] - positions[2] - 1);
                }
                
                const std::string packageFilePath = PACKAGE_PATH + packageName + "/";   // (listed above: a folder)
    
                const bool newStarred = !packageStarred;
    
                const std::string displayName = listItemText(packageStarred, newPackageName, packageName);

                
                
                tsl::elm::ListItem* listItem = new tsl::elm::ListItem(displayName, "");
                listItem->enableShortHoldKey();
                listItem->enableLongHoldKey();

                std::string displayVersion;

                if (!hidePackageVersions) {
                    displayVersion.reserve(64);
                    displayVersion = cleanVersionLabels ? cleanVersionLabel(packageVersion) : packageVersion;
                    listItem->setValue(displayVersion, true);
                    listItem->setBaseValueColor(usePackageVersions ? tsl::ultPackageVersionTextColor : tsl::packageVersionTextColor);
                }
                listItem->setBaseTextColor(packageUnsupported ? tsl::warningTextColor : usePackageTitles ? tsl::ultPackageTextColor : tsl::packageTextColor);
                listItem->disableClickAnimation();

                // Combo return: position the cursor on the package the user was browsing.
                // Uses contains-match (exactMatch=false) — same as the B-button return path —
                // to stay robust against any subtle m_text transformations (translations,
                // unicode conversion) that could break a byte-exact comparison.
                if (!comboReturnPackageName.empty() && packageName == comboReturnPackageName) {
                    comboReturnPackageName.clear();
                    jumpItemName = displayName;
                    jumpItemValue = hidePackageVersions ? "" : displayVersion;
                    jumpItemExactMatch.store(false, std::memory_order_release);
                }
                
                const size_t listIndex = listNames.size();
                listNames.emplace_back(displayName, false);
                listItem->setClickListener([this, listIndex, packageFilePath, newStarred, packageName, newPackageName, packageVersion, displayVersion, packageUnsupported](s64 keys) {
                    if (runningInterpreter.load(acquire)) return false;
                    
                    if (simulatedMenu.load(std::memory_order_acquire)) {
                        keys |= SYSTEM_SETTINGS_KEY;
                    }
                
                    // Check for single key press (no other keys)
                    const s64 cleanKeys = keys & ALL_KEYS_MASK;
                    
                    if (keys & KEY_A && cleanKeys == KEY_A && !(keys & ~KEY_A & ALL_KEYS_MASK)) {
                        if (packageUnsupported) {
                            if (tsl::notification) {
                            #ifdef __SWITCH2__
                                tsl::notification->showNow(ult::NOTIFY_HEADER+SWITCH2_INCOMPATIBLE, 22);
                            #else
                                tsl::notification->showNow(ult::NOTIFY_HEADER+SWITCH1_INCOMPATIBLE, 22);
                            #endif
                            }
                            return true;
                        }
                        inMainMenu.store(false, std::memory_order_release);
                        
                        runPackageBootCommands(packageFilePath, packageName);
                        loadPackageTranslations(packageFilePath);   // its lang/ (optional), not the root package's

                        packageRootLayerTitle = newPackageName;
                        packageRootLayerName = packageName;
                        packageRootLayerVersion = packageVersion;
                
                        returnJumpItemName = listItemText(!newStarred, newPackageName, packageName);
                        returnJumpItemValue = displayVersion;
                
                        tsl::clearGlyphCacheNow.store(true, release);
                        tsl::swapTo<PackageMenu>(SwapDepth(2), packageFilePath, "");
                        return true;
                    }
                    
                    if (keys & STAR_KEY && cleanKeys == STAR_KEY && !(keys & ~STAR_KEY & ALL_KEYS_MASK)) {
                        if (!packageName.empty()) {
                            setIniFileValue(PACKAGES_INI_FILEPATH, packageName, STAR_STR, newStarred ? TRUE_STR : FALSE_STR);
                        }
                        
                        skipJumpReset.store(true, release);
                        jumpItemName = listItemText(newStarred, newPackageName, packageName);
                        jumpItemValue = displayVersion;
                        jumpItemExactMatch.store(true, release);
                        
                        finishStarAction();
                        return true;
                    }
                    
                    if (keys & SETTINGS_KEY && cleanKeys == SETTINGS_KEY && !(keys & ~SETTINGS_KEY & ALL_KEYS_MASK)) {
                        prepareSettingsNavigation();
                        setSettingsReturnFallbacks(listIndex);
                        returnJumpItemName = listItemText(!newStarred, newPackageName, packageName);
                        returnJumpItemValue = displayVersion;
                        //tsl::shiftItemFocus(listItem);
                        tsl::changeTo<SettingsMenu>(packageName, PACKAGE_STR, newPackageName, packageVersion);
                        triggerSettingsFeedback();
                        return true;
                    }
                    
                    if (keys & SYSTEM_SETTINGS_KEY && cleanKeys == SYSTEM_SETTINGS_KEY && !(keys & ~SYSTEM_SETTINGS_KEY & ALL_KEYS_MASK)) {
                        returnJumpItemName = listItemText(!newStarred, newPackageName, packageName);
                        returnJumpItemValue = displayVersion;
                        return true;
                    }
                    
                    return false;
                });
                
                list->addItem(listItem);
            }
    
            packageSet.clear();
            
            if (drawHiddenTab && !inHiddenMode.load(std::memory_order_acquire) && !hideHidden) {
                if (!anyPackage) addListHeader(list, false);   // only hidden packages: the header above it
                addHiddenTab(list, false);
                listNames.emplace_back(hiddenTabName(false), false);
                anyPackage = true;
            }
        }
        return anyPackage;
    }

    // The root package's commands (not in hidden mode). Returns noClickableItems as drawCommandsMenu.
    bool addRootPackage(tsl::elm::List* list) {
        if (inHiddenMode.load(std::memory_order_acquire)) return false;
        std::string pageLeftName, pageRightName, pathPattern, pathPatternOn, pathPatternOff;
        bool usingPages = false;
        const PackageHeader packageHeader = getPackageHeaderFromIni(PACKAGE_PATH);
        loadPackageTranslations(PACKAGE_PATH);   // its lang/ (optional): for its items only
        const bool noClickableItems = drawCommandsMenu(list, packageIniPath, packageConfigIniPath, packageHeader, "", pageLeftName, pageRightName,
            PACKAGE_PATH, LEFT_STR, "package.ini", this->dropdownSection, 0, pathPattern, pathPatternOn, pathPatternOff, usingPages, false);
        unloadPackageTranslations();
        return noClickableItems;
    }

    /**
     * @brief Handles user input for the main menu overlay.
     *
     * Processes user input and responds accordingly within the main menu overlay.
     * Captures key presses and performs actions based on user interactions.
     *
     * @param keysDown A bitset representing keys that are currently pressed.
     * @param keysHeld A bitset representing keys that are held down.
     * @param touchInput Information about touchscreen input.
     * @param leftJoyStick Information about the left joystick input.
     * @param rightJoyStick Information about the right joystick input.
     * @return `true` if the input was handled within the overlay, `false` otherwise.
     */
    virtual bool handleInput(uint64_t keysDown, uint64_t keysHeld, touchPosition touchInput, JoystickPosition leftJoyStick, JoystickPosition rightJoyStick) override {
        unloadPackageTranslations();   // back from a page of the root package's: none on the main menu
        serviceResultFooterRestore(this);
        
        if (handleCommandHold(keysDown, keysHeld, packageIniPath)) return true;

        if (ult::launchingOverlay.load(acquire)) return true;

        const bool isRunningInterp = runningInterpreter.load(acquire);
        const bool isTouching = stillTouching.load(acquire);
        
        if (isRunningInterp)
            return handleRunningInterpreter(keysDown, keysHeld);
    
        if (lastRunningInterpreter.exchange(false, std::memory_order_acq_rel)) {
            handleInterpreterCompletion(packageConfigIniPath, this);
            return true;
        }
        
        if (ult::refreshWallpaperNow.exchange(false, std::memory_order_acq_rel))
            handleWallpaperReload();

        if (ult::refreshCombos.exchange(false, std::memory_order_acq_rel))
            tsl::hlp::loadEntryKeyCombos();

        if (handleGoBackAfter()) return true;
    
        if (refreshPage.load(acquire) && !isTouching) {
            refreshPage.store(false, release);

            tsl::swapTo<MainMenu>(hiddenMenuMode, dropdownSection);
            if (wasInHiddenMode) {
                skipJumpReset.store(true, release);
                jumpItemName = hiddenTabName(hiddenMenuMode != PACKAGES_STR);
                jumpItemValue = DROPDOWN_SYMBOL;
                jumpItemExactMatch.store(true, release);
                wasInHiddenMode = false;
            }
            return true;
        }
    
        // Common condition for back key handling
        const bool backKeyPressed = !isTouching && ((((keysDown & KEY_B)) && !(keysHeld & ~KEY_B & ALL_KEYS_MASK)));
        
        if (!dropdownSection.empty() && !returningToMain) {
            resetSimulatedInputs();
    
            if (backKeyPressed) {
                allowSlide.exchange(false, std::memory_order_acq_rel);
                unlockedSlide.exchange(false, std::memory_order_acq_rel);
                returningToMain = true;
                tsl::goBack();
                return true;
            }
        }
        
        if (inMainMenu.load(acquire) && !inHiddenMode.load(std::memory_order_acquire) && dropdownSection.empty()) {
            if (triggerMenuReload || triggerMenuReload2) {
                triggerMenuReload = triggerMenuReload2 = false;
                disableSound.store(true, std::memory_order_release);
                ult::launchingOverlay.store(true, std::memory_order_release);

                // Load INI data once and modify in memory
                {
                    auto iniData = getParsedDataFromIniFile(ULTRAHAND_CONFIG_INI_PATH);
                    auto& ultrahandSection = iniData[ULTRAHAND_PROJECT_NAME];
                    
                    // Make all changes in memory
                    if (menuMode == PACKAGES_STR) {
                        ultrahandSection["to_packages"] = FALSE_STR;
                    }
                    ultrahandSection[IN_OVERLAY_STR] = TRUE_STR;
                    
                    // Write back once
                    saveIniFileData(ULTRAHAND_CONFIG_INI_PATH, iniData);
                }

                tsl::setNextOverlay(OVERLAY_PATH+"ovlmenu.ovl", "--skipCombo --comboReturn");
                tsl::Overlay::get()->close();
            }
            
            if (!freshSpawn && !returningToMain && !returningToHiddenMain) {

                const bool onLeftPage = (!usePageSwap && menuMode != PACKAGES_STR) || (usePageSwap && menuMode != OVERLAYS_STR);
                
                //bool wasSimulated = false;
                {
                    if (simulatedNextPage.exchange(false, std::memory_order_acq_rel)) {
                        if (onLeftPage) {
                            keysDown |= KEY_DRIGHT;
                        }
                        else {
                            keysDown |= KEY_DLEFT;
                        }
                        //wasSimulated = true;
                    }
                }
                
                // Cache slide conditions
                
                const bool onTrack = onTrackBar.load(acquire);
                const bool slideAllowed = allowSlide.load(acquire);
                const bool slideUnlocked = unlockedSlide.load(acquire);
                const bool slideCondition = ((!slideAllowed && !slideUnlocked && onTrack) || (onTrack && keysHeld & KEY_R)) || !onTrack;
                
                // Helper lambda to reset navigation state
                auto resetNavState = [&]() {
                    {
                        jumpItemName.clear();
                        jumpItemValue.clear();
                        jumpItemExactMatch.store(true, release);
                        returnJumpItemName.clear();
                        returnJumpItemValue.clear();
                    }
                    allowSlide.store(false, release);
                    unlockedSlide.store(false, release);
                };
                
                {
                    const bool wantRight = onLeftPage && (keysDown & KEY_RIGHT) &&
                        (!onTrack ? !(keysHeld & ~KEY_RIGHT & ALL_KEYS_MASK) : !(keysHeld & ~KEY_RIGHT & ~KEY_R & ALL_KEYS_MASK));
                    const bool wantLeft  = !onLeftPage && (keysDown & KEY_LEFT) &&
                        (!onTrack ? !(keysHeld & ~KEY_LEFT & ALL_KEYS_MASK) : !(keysHeld & ~KEY_LEFT & ~KEY_R & ALL_KEYS_MASK));
                    if (!singlePage && !isTouching && slideCondition && (wantRight || wantLeft)) {
                        {
                            //bool expected = false;
                            //if (tsl::elm::s_swapPending.compare_exchange_strong(
                            //        expected, true, std::memory_order_acq_rel)) {
                            //    currentMenu = onLeftPage ? (usePageSwap ? OVERLAYS_STR : PACKAGES_STR)
                            //                             : (usePageSwap ? PACKAGES_STR : OVERLAYS_STR);
                            //    resetNavState();
                            //    tsl::swapTo<MainMenu>();
                            //    
                            //    //if (!wasSimulated)
                            //    //    triggerNavigationFeedback();
                            //    //else {
                            //    //    triggerRumbleClick.store(true, release);
                            //    //    signalHaptics();
                            //    //}
                            //    triggerNavigationFeedback();
                            //}
                            currentMenu = onLeftPage ? (usePageSwap ? OVERLAYS_STR : PACKAGES_STR)
                                                     : (usePageSwap ? PACKAGES_STR : OVERLAYS_STR);
                            
                            // Save cursor for the page we're leaving; restore cursor for the page we're entering
                            //if (usePageRecall) {
                            {
                                if (onLeftPage) {
                                    mainMenuLeftItem   = s_lastFocusedItemText;
                                    mainMenuLeftOffset = tsl::elm::s_lastListOffset;
                                    jumpItemName       = mainMenuRightItem;
                                    tsl::elm::setJumpOffsetHint(jumpItemName, mainMenuRightOffset);
                                } else {
                                    mainMenuRightItem   = s_lastFocusedItemText;
                                    mainMenuRightOffset = tsl::elm::s_lastListOffset;
                                    jumpItemName        = mainMenuLeftItem;
                                    tsl::elm::setJumpOffsetHint(jumpItemName, mainMenuLeftOffset);
                                }
                                jumpItemValue.clear();
                                jumpItemExactMatch.store(false, release);
                                skipJumpReset.store(true, release);
                            }
                            tsl::swapTo<MainMenu>();
                            resetNavState();
                            triggerNavigationFeedback();
                            return true;
                        }
                    }
                }
    
                if (backKeyPressed) {
                    allowSlide.exchange(false, std::memory_order_acq_rel);
                    unlockedSlide.exchange(false, std::memory_order_acq_rel);
                    if (tsl::notification && tsl::notification->isActive()) {
                        tsl::Overlay::get()->closeAfter();
                        tsl::Overlay::get()->hide(true);
                        startRootExitCommands();
                    } else {
                        ult::launchingOverlay.store(true, std::memory_order_release);
                        exitingUltrahand.store(true, release);

                        tsl::setNextOverlay(OVERLAY_PATH+"ovlmenu.ovl");
                        tsl::Overlay::get()->close();
                    }

                    
                    return true;
                }
    
                if (simulatedMenu.load(std::memory_order_acquire)) {
                    keysDown |= SYSTEM_SETTINGS_KEY;
                }
    
                if (!isTouching && (((keysDown & SYSTEM_SETTINGS_KEY && !(keysHeld & ~SYSTEM_SETTINGS_KEY & ALL_KEYS_MASK))))) {
                    inMainMenu.store(false, std::memory_order_release);
                    skipJumpReset.store(false, std::memory_order_release);
                    tsl::changeTo<UltrahandSettingsMenu>();
                    triggerMainSettingsFeedback();
                    return true;
                }
            }
        }
        
        if (!inMainMenu.load(acquire) && inHiddenMode.load(std::memory_order_acquire) && !returningToHiddenMain && !returningToMain) {
            simulatedNextPage.exchange(false, std::memory_order_acq_rel);
    
            if (backKeyPressed) {
                // Check if we're in hidden mode with no underlying menu to go back to
                if (hiddenMenuMode == OVERLAYS_STR || hiddenMenuMode == PACKAGES_STR) {
                    const bool fromHiddenOverlays = (hiddenMenuMode == OVERLAYS_STR);
                    inMainMenu.store(true, std::memory_order_release);
                    inHiddenMode.store(false, std::memory_order_release);
                    hiddenMenuMode.clear();
                    {
                        // Load INI data once and modify in memory
                        auto iniData = getParsedDataFromIniFile(ULTRAHAND_CONFIG_INI_PATH);
                        auto& ultrahandSection = iniData[ULTRAHAND_PROJECT_NAME];
                        
                        // Clear both values in memory
                        ultrahandSection[IN_HIDDEN_OVERLAY_STR].clear();
                        ultrahandSection[IN_HIDDEN_PACKAGE_STR].clear();
                        
                        // Write back once
                        saveIniFileData(ULTRAHAND_CONFIG_INI_PATH, iniData);
                    }

                    {
                        skipJumpReset.store(true, release);
                        jumpItemName = hiddenTabName(fromHiddenOverlays);
                        jumpItemValue = DROPDOWN_SYMBOL;
                        jumpItemExactMatch.store(true, release);
                    }
                    
                    returningToMain = true;
                    tsl::swapTo<MainMenu>();
                    return true;
                }
    
                returningToMain = true;
                inHiddenMode.exchange(false, std::memory_order_acq_rel);
                
                if (reloadMenu2) {
                    tsl::swapTo<MainMenu>();
                    reloadMenu2 = false;
                    return true;
                }
                
                allowSlide.exchange(false, std::memory_order_acq_rel);
                unlockedSlide.exchange(false, std::memory_order_acq_rel);
                tsl::goBack();
                return true;
            }

            if (simulatedMenu.load(std::memory_order_acquire)) {
                keysDown |= SYSTEM_SETTINGS_KEY;
            }
            
            if (!isTouching && (((keysDown & SYSTEM_SETTINGS_KEY && !(keysHeld & ~SYSTEM_SETTINGS_KEY & ALL_KEYS_MASK))))) {
                inMainMenu.store(false, std::memory_order_release);
                skipJumpReset.store(false, std::memory_order_release);
                lastMenu = "hiddenMenuMode";
                reloadMenu = false;
                reloadMenu2 = false;
                tsl::changeTo<UltrahandSettingsMenu>();
                triggerMainSettingsFeedback();
                return true;
            }
        }
        
        if (freshSpawn && !(keysDown & KEY_B))
            freshSpawn = false;
        
        if (returningToMain) {
            if (!(keysDown & KEY_B)) {
                returningToMain = false;
                inMainMenu.store(true, std::memory_order_release);
            }
            return true; // consume all input (including B) while transition is pending
        }
        if (returningToHiddenMain) {
            if (!(keysDown & KEY_B)) {
                returningToHiddenMain = false;
                inHiddenMode.store(true, std::memory_order_release);
            }
            return true; // consume all input (including B) while transition is pending
        }
    
        handleTriggerExit();

        return false;
    }
};


// Extract the settings initialization logic into a separate method
void initializeSettingsAndDirectories() {
    versionLabel = cleanVersionLabel(APP_VERSION) + " " + DIVIDER_SYMBOL + " " + loaderTitle + " " + getLoaderVersion();

    // Create necessary directories
    // (FLAGS_PATH and ASSETS_PATH are covered by their notifications/ subfolders:
    //  createDirectory makes every missing level of a path)
    createDirectory(PACKAGE_PATH);
    createDirectory(LANG_PATH);
    createDirectory(NOTIFICATIONS_FLAGS_PATH);
    createDirectory(NOTIFICATIONS_PATH);
    createDirectory(THEMES_PATH);
    createDirectory(CACHE_PATH);
    createDirectory(WALLPAPERS_PATH);
    createDirectory(SOUNDS_PATH);
    createDirectory(LOADED_SOUNDS_PATH);
    createDirectory(NOTIFICATIONS_ICONS_PATH);

    bool needsUpdate = false;
    std::map<std::string, std::map<std::string, std::string>> iniData;

    // (a missing file reads as empty; only an existing one gets the retries)
    iniData = getParsedDataFromIniFile(ULTRAHAND_CONFIG_INI_PATH);
    if ((iniData.empty() || iniData[ULTRAHAND_PROJECT_NAME].empty()) && isFile(ULTRAHAND_CONFIG_INI_PATH)) {
        for (int i = 0; i < 3; i++) {
            if (iniData.empty() || iniData[ULTRAHAND_PROJECT_NAME].empty()) {
                svcSleepThread(100'000);
                iniData = getParsedDataFromIniFile(ULTRAHAND_CONFIG_INI_PATH);
            } else {
                break;
            }
        }
    }

    auto& sec = iniData[ULTRAHAND_PROJECT_NAME];

    // Same section as the startup parseOverlaySettings() applied? (Checked before any
    // default is added below.) If so, the closing re-parse in copyTeslaKeyComboToUltrahand()
    // would only reload config.ini, the language and the theme again, so it is skipped.
    const bool sameAsParsed = tsl::impl::s_parsedSettingsHash != 0 &&
                              tsl::impl::hashSettingsSection(sec) == tsl::impl::s_parsedSettingsHash;
    // What parseOverlaySettings() set for the flags this function also sets (with a
    // stricter "== true" reading): the skipped re-parse would have set them back to these.
    const bool parsedHideHidden = hideHidden, parsedPageSwap = usePageSwap,
               parsedRightAlignment = useRightAlignment, parsedStickNavigation = ult::useStickNavigation;

    // Write-back only: provision any missing keys with their defaults.
    // All variables are already set correctly by parseOverlaySettings.
    // This pass ensures the INI file is complete so settings menus always reflect real values.
    auto ensureDefault = [&](const char* keyStr, const std::string& def) {
        const std::string key(keyStr);
        if (sec.count(key) == 0) { sec[key] = def; needsUpdate = true; }
    };

    // Shared keys (variables set by parseOverlaySettings — INI write-back only)
    ensureDefault("dynamic_logo",             FALSE_STR);
    ensureDefault("uniform_logo",             FALSE_STR);
    ensureDefault("switch_2_style",            TRUE_STR);
    ensureDefault("text_border",               TRUE_STR);
    ensureDefault("frosted_glass",             FALSE_STR);
    ensureDefault("glass_use_background_color", TRUE_STR);
    ensureDefault("dynamic_tables",            TRUE_STR);
    ensureDefault("selection_bg",             TRUE_STR);
    ensureDefault("selection_text",           FALSE_STR);
    ensureDefault("selection_value",          FALSE_STR);
    ensureDefault("bottom_line",              FALSE_STR);
    ensureDefault("ultrahand_version",        FALSE_STR);
    ensureDefault("divider_lines",            FALSE_STR);
    ensureDefault("edge_line",                FALSE_STR);
    ensureDefault("launch_combos",            TRUE_STR);
    ensureDefault("sound_effects",            TRUE_STR);
    {   // Carry the pre-2.6.0 haptic_feedback value over to both haptics settings.
        // Without it, button haptics default to off and touch haptics to on.
        const auto old = sec.find("haptic_feedback");
        const bool hasOld = old != sec.end();
        const std::string v = (hasOld && old->second == TRUE_STR) ? TRUE_STR : FALSE_STR;
        ensureDefault("button_haptics",       v);
        ensureDefault("touch_haptics",        hasOld ? v : TRUE_STR);
    }
    ensureDefault("auto_ntp_sync",            TRUE_STR);
    ensureDefault("swipe_to_open",            TRUE_STR);
    ensureDefault("stick_navigation",          TRUE_STR);
    ensureDefault("opaque_screenshots",       TRUE_STR);
    #ifdef __SWITCH2__
    ensureDefault("hidpi",                    TRUE_STR);
    #endif
    ensureDefault("silence_notifications",    FALSE_STR);
    ensureDefault("notifications",            TRUE_STR);
    ensureDefault("notifications_hotkey",     TRUE_STR);
    {   // Before 2.7.3 (no Compact Size yet) 8 was the default and the most: it carries over as Uncapped
        const auto old = sec.find("max_notifications");
        if (old != sec.end() && old->second == "8" && sec.count("notifications_compact_size") == 0) {
            sec.erase(old);
            tsl::maxNotifications = tsl::NotificationPrompt::MAX_VISIBLE;
        }
        ensureDefault("max_notifications",    std::to_string(tsl::NotificationPrompt::MAX_VISIBLE));
        ensureDefault("notifications_compact_size", COMPACT_NOTIFICATIONS_DEFAULT ? TRUE_STR : FALSE_STR);
    }
    ensureDefault("hold_duration",            "2000");
    ensureDefault("master_volume_mode",       "both");
    ensureDefault("hide_clock",               FALSE_STR);
    ensureDefault("hide_battery",             TRUE_STR);
    ensureDefault("hide_pcb_temp",            TRUE_STR);
    ensureDefault("hide_soc_temp",            TRUE_STR);
    ensureDefault("dynamic_widget_border",    FALSE_STR);
    ensureDefault("dynamic_widget_colors",    TRUE_STR);
    ensureDefault("hide_widget_backdrop",     FALSE_STR);
    ensureDefault("center_widget_alignment",  TRUE_STR);
    ensureDefault("extended_widget_backdrop", TRUE_STR); // inverted: true = extended backdrop off
    ensureDefault("datetime_format",          DEFAULT_DT_FORMAT);
    ensureDefault(DEFAULT_LANG_STR.c_str(),   "en");

    // [memory] custom_overlay_memory_MB: the 5th "Overlay Memory" option in Settings
    // (12 MB and up; 4 / 6 / 8 / 10 MB are always listed). Nothing is written by
    // default. Only when the key is absent and the overlay heap is already 12 MB or more
    // (e.g. set by another tool) is that size recorded, so the slider can return to it.
    // An existing value is never touched. (Heap sizes are multiples of 2 MB, so the
    // value passes the Settings page's ">= 12 and even" check.)
    #ifndef __SWITCH2__   // (its slider sets the loader's heap: fixed sizes)
    {
        auto& memSec = iniData[MEMORY_STR];
        if (memSec.count("custom_overlay_memory_MB") == 0) {
            const u32 heapMB = bytesToMB(static_cast<u64>(getCurrentHeapSize()));
            if (heapMB >= 12) {
                memSec["custom_overlay_memory_MB"] = ult::to_string(heapMB);
                needsUpdate = true;
            }
        }
    }
    #endif

    // Launcher-only keys (variables also set by parseOverlaySettings where accessible,
    // the rest are static to main.cpp so setDefaultValue is still needed here)
    auto setDefaultValue = [&](const char* keyStr, const std::string& def, bool& flag) {
        const std::string key(keyStr);
        if (sec.count(key) > 0) flag = (sec.at(key) == TRUE_STR);
        else { sec[key] = def; flag = (def == TRUE_STR); needsUpdate = true; }
    };

    setDefaultValue("hide_user_guide",        FALSE_STR, hideUserGuide);
    setDefaultValue("home_shortcut",          TRUE_STR,  useHomeShortcut);
    // Single Page replaces Packages Menu (hide_packages): one hidden before starts on (the
    // old key is left as it is, for an older version)
    if (sec.count("single_page") == 0) {
        sec["single_page"] = (sec.count("hide_packages") && sec.at("hide_packages") == TRUE_STR) ? TRUE_STR : FALSE_STR;
        needsUpdate = true;
    }
    setDefaultValue("single_page",            FALSE_STR, useSinglePage);
    setDefaultValue("inline_packages",        FALSE_STR, useInlinePackages);
    setDefaultValue("root_package_first",     FALSE_STR, useRootPackageFirst);
    setDefaultValue("hide_hidden",            FALSE_STR, hideHidden);  // also set by parseOverlaySettings
    setDefaultValue("hide_delete",            FALSE_STR, hideDelete);
    if (requiresLNY2)
        setDefaultValue("hide_unsupported",   FALSE_STR, hideUnsupported);
    setDefaultValue("clean_version_labels",   FALSE_STR, cleanVersionLabels);
    setDefaultValue("hide_overlay_versions",  FALSE_STR, hideOverlayVersions);
    setDefaultValue("hide_package_versions",  FALSE_STR, hidePackageVersions);
    setDefaultValue("libultrahand_titles",    FALSE_STR, useLibultrahandTitles);
    setDefaultValue("libultrahand_versions",  TRUE_STR,  useLibultrahandVersions);
    setDefaultValue("package_titles",         FALSE_STR, usePackageTitles);
    setDefaultValue("package_versions",       TRUE_STR,  usePackageVersions);
    setDefaultValue("in_package_titles",      FALSE_STR, useInPackageTitles);
    setDefaultValue("page_swap",              FALSE_STR, usePageSwap);        // also set by parseOverlaySettings
    //setDefaultValue("page_recall",            TRUE_STR,  usePageRecall);
    //setDefaultValue("launch_recall",          TRUE_STR,  useLaunchRecall);
    setDefaultValue("right_alignment",        FALSE_STR, useRightAlignment);  // also set by parseOverlaySettings
    setDefaultValue("startup_notification",   TRUE_STR,  useStartupNotification);

    // State keys — read current value, provision default if missing
    ensureDefault(IN_OVERLAY_STR.c_str(), FALSE_STR);
    inOverlay  = (sec.at(IN_OVERLAY_STR) == TRUE_STR);
    if (sec.count("to_packages") > 0) {
        trim(sec["to_packages"]);
        toPackages = (sec["to_packages"] == TRUE_STR);
    }

    // Load numeric Ultrahand-only settings that aren't handled by parseOverlaySettings
    ult::useStickNavigation = (sec.at("stick_navigation") != ult::FALSE_STR);
    holdDurationMs = static_cast<u64>(std::max(500, std::min(ult::stoi(sec.at("hold_duration")), 5000)));

    if (needsUpdate)
        saveIniFileData(ULTRAHAND_CONFIG_INI_PATH, iniData);

    // Sync combo and set initial menu page (run once)
    bool skippedReparse = false;
    // The Ultrahand combo as on disk now (iniData was just read, and saved if defaults were added).
    const auto comboIt = sec.find(KEY_COMBO_STR);
    const std::string ultrahandCombo = (comboIt != sec.end()) ? comboIt->second : std::string();
    updateMenuCombos = copyTeslaKeyComboToUltrahand(!sameAsParsed || needsUpdate, &skippedReparse, &ultrahandCombo);
    if (skippedReparse) {
        hideHidden = parsedHideHidden;
        usePageSwap = parsedPageSwap;
        useRightAlignment = parsedRightAlignment;
        ult::useStickNavigation = parsedStickNavigation;
    }

    static bool hasInitialized = false;
    if (!hasInitialized) {
        currentMenu = usePageSwap ? PACKAGES_STR : OVERLAYS_STR;
        hasInitialized = true;
    }
}

/**
 * @brief The `Overlay` class manages the main overlay functionality.
 *
 * This class is responsible for handling the main overlay, which provides access to various application features and options.
 * It initializes necessary services, handles user input, and manages the transition between different menu modes.
 */
class Overlay : public tsl::Overlay {
public:
    /**
     * @brief Performs actions when the overlay becomes visible.
     *
     * This function is called when the overlay transitions from an invisible state to a visible state.
     * It can be used to perform actions or updates specific to the overlay's visibility.
     */
    virtual void onShow() override {
        rootExitDue = true;
    }
    
    /**
     * @brief Performs actions when the overlay becomes visible.
     *
     * This function is called when the overlay transitions from an invisible state to a visible state.
     * It can be used to perform actions or updates specific to the overlay's visibility.
     */
    virtual void onHide() override {
        // Files may change while hidden: drop the pages' cached file info now. (Not in
        // onShow: the first page is built before it, and its info would be thrown away.)
        fileInfoEpoch.fetch_add(1, std::memory_order_acq_rel);
        overlayFilesEpoch.fetch_add(1, std::memory_order_acq_rel);
        triggerBootCommands = true;
    } 

    /**
     * @brief The open combo or swipe while an exit waited on a notification (hidden).
     *
     * Puts up the first page (Overlays, or Packages with page swap) as a fresh start would,
     * with no page, cursor or return memory, in place of a relaunch (no blink). Runs on the
     * main thread between frames, while hidden.
     */
    virtual bool reopenFresh() override {
        // Commands still running use the pages: relaunch instead
        if (ult::runningInterpreter.load(std::memory_order_acquire)) return false;

        // First, so a package page's exit commands still run (it checks returningToMain)
        this->dropPages();

        // Hidden without onHide (no fade): files may have changed since
        fileInfoEpoch.fetch_add(1, std::memory_order_acq_rel);
        overlayFilesEpoch.fetch_add(1, std::memory_order_acq_rel);

        // A package opened by its launch combo (--package) is no longer what's open, and
        // Ultrahand isn't being left after all
        exitingUltrahand.store(false, std::memory_order_release);
        selectedPackage.clear();
        lastOverlayFilename.clear();   // as a fresh start that wasn't a combo return
        lastOverlayMode.clear();
        lastOpenPackagePath.clear();
        comboReturnOverlayFilename.clear();
        comboReturnOverlayMode.clear();
        comboReturnPackageName.clear();
        isComboReturnFrom = isComboReturnPackage = false;
        while (!returnContextStack.empty()) returnContextStack.pop();
        lastOpenDropdownSection.clear();
        lastOpenCurrentPage.clear();
        lastOpenPackageName.clear();
        lastOpenPageHeader.clear();
        lastOpenNestedLayer = 0;

        // Page and cursor memory
        mainMenuLeftItem.clear();
        mainMenuRightItem.clear();
        mainMenuLeftOffset = mainMenuRightOffset = -1.0f;
        pkgPageCursors.clear();
        pkgPageOffsets.clear();
        jumpItemName.clear();
        jumpItemValue.clear();
        jumpItemExactMatch.store(true, std::memory_order_release);
        returnJumpItemName.clear();
        returnJumpItemValue.clear();
        skipJumpReset.store(false, std::memory_order_release);

        // Menu state
        lastMenu.clear();
        lastMenuMode.clear();
        lastPackageMenu.clear();
        returningToMain = returningToHiddenMain = returningToSettings = false;
        returningToPackage = returningToSubPackage = returningToSelectionMenu = false;
        inPackageMenu = inSubPackageMenu = inScriptMenu = inSelectionMenu = wasInHiddenMode = false;
        nestedMenuCount = 0;
        inHiddenMode.store(false, std::memory_order_release);
        toPackages = false;
        freshSpawn = true;
        currentMenu = usePageSwap ? PACKAGES_STR : OVERLAYS_STR;
        selectedListItem = lastSelectedListItem = nullptr;   // their pages are gone

        this->startWith<MainMenu>();
        return true;
    }

    /**
     * @brief Loads the initial graphical user interface (GUI) for the overlay.
     *
     * This function is responsible for loading the initial GUI when the overlay is launched.
     * It returns a unique pointer to the GUI element that will be displayed as the overlay's starting interface.
     * You can also pass arguments to the constructor of the GUI element if needed.
     *
     * @return A unique pointer to the initial GUI element.
     */
    virtual std::unique_ptr<tsl::Gui> loadInitialGui() override {

        initializeSettingsAndDirectories();
        STARTUP_MARK("settings sync + dirs");

        // Combo-return handling, gated on useLaunchRecall.
        // All side-effect work was intentionally deferred from main() to here so it
        // only runs when the feature is actually enabled.  initializeSettingsAndDirectories()
        // has already run, so we drive toPackages directly instead of going through the INI.
        //if (isComboReturnFrom && !ult::useLaunchRecall) {
        //    comboReturnOverlayFilename.clear();
        //    comboReturnOverlayMode.clear();
        //    setUltrahandConfig(IN_HIDDEN_OVERLAY_STR, FALSE_STR);
        //}
        if (isComboReturnPackage) {
            //if (ult::useLaunchRecall) {
            {
                // Apply the tab-switch and hidden-mode effects that main() used to write
                // into the INI.  toPackages is set directly since initializeSettingsAndDirectories()
                // already ran.  The hidden-package INI flag is still written so createUI() sees it.
                toPackages = true;
                if (parseValueFromIniSection(PACKAGES_INI_FILEPATH, comboReturnPackageName, HIDE_STR) == TRUE_STR)
                    setUltrahandConfig(IN_HIDDEN_PACKAGE_STR, TRUE_STR);
            //} else {
            //    comboReturnPackageName.clear();
            }
        }

        // Defensive: a confirmed combo-driven relaunch always wins over an "open" restore.
        // --comboReturnFrom / --comboReturnPackage are only ever attached by tesla.hpp's own
        // Case 1 / Case 2 / self-return combo paths, so their presence here is a certain sign
        // this boot is a genuine combo return, not a plain back-out from an "open"-launched
        // overlay. The combo choke point in tesla.hpp already deletes the return-context file
        // the instant a combo fires, but that choke point only exists in overlays built against
        // this updated libultrahand -- an older or third-party overlay opened via "open" won't
        // have it, so a combo fired from inside one of those can leave the file stale. Clearing
        // it here too means a genuine combo return can never be shadowed by a leftover restore,
        // no matter what the opened overlay's own binary does or doesn't clean up.
        if (isComboReturnFrom || isComboReturnPackage) {
            if (isFile(OPEN_RETURN_CONTEXT_FILEPATH))
                deleteFileOrDirectory(OPEN_RETURN_CONTEXT_FILEPATH);
        }

        // "open" return-context restore: if this relaunch is a plain back-out from an overlay
        // launched via the "open" package command (as opposed to a launch-combo switch, which
        // deletes this file outright), restore the exact package/section/page/item the user
        // was on before "open" fired. Single-use: loadOpenReturnContext() already deleted the
        // file by the time it returns, so any later boot is unaffected either way.
        {
            OpenReturnContextData restoreData;
            if (loadOpenReturnContext(restoreData)) {
                for (const auto& ancestor : restoreData.ancestors)
                    returnContextStack.push(ancestor);

                // Restore left/right page cursor memory for every level touched by this
                // return context (the leaf's own level plus every ancestor's), so swiping
                // to the other page after landing — now or after backing out further —
                // recalls the same item it would have had this process never exited.
                pkgPageCursors = std::move(restoreData.pageCursors);

                const ReturnContext& leaf = restoreData.leaf;

                // Prime the header title/version/color cache exactly as MainMenu's package-list
                // click handler does (the package's own ini header, falling back to the folder
                // name, translated by the packages folder's lang/) before landing on the leaf.
                // This restore can drop directly onto a nested dropdown/sub-menu level, which —
                // unlike normal navigation from MainMenu — never runs the code that would
                // otherwise prime this cache, leaving the header stale/wrong (falling through to
                // a blank or bare-folder-name title) until the user backs all the way out to
                // MainMenu and back in again.
                //
                // This must be primed from the ROOT-level (nestedLayer 0) context, never from
                // the leaf itself when the leaf is a dropdown/forwarder several hops deep. A
                // forwarder (";mode=forwarder") can point nestedLayer >= 1 at a completely
                // different packagePath/packageName — a sub-ini with no title/version/color of
                // its own — that normally just inherits whatever packageRootLayerTitle the true
                // root already primed (see the `nestedLayer == 0` gate in createUI()). Priming
                // from the leaf in that case would overwrite the real package title with
                // whatever that sub-ini's folder/filename happens to be, even though its
                // pageHeader (the breadcrumb subtitle, e.g. "Settings") is correctly inherited
                // and left untouched — that part was never the bug. The true root-level frame
                // is always the oldest entry in the ancestor chain when ancestors exist, since
                // nesting depth only ever increases while navigating deeper (nestedLayer 0 is
                // always pushed before nestedLayer 1, which is always pushed before nestedLayer
                // 2, etc.), so it's always the first element once captureOpenReturnContext() has
                // reversed the stack to oldest-first. Only when there are no ancestors at all is
                // the leaf itself the root (i.e. "open" was invoked directly from the top-level
                // package view, not from inside any dropdown/forwarder).
                {
                    const ReturnContext& rootFrame = restoreData.ancestors.empty() ? leaf : restoreData.ancestors.front();

                    const std::string folderName = getNameFromPath(rootFrame.packagePath);
                    const std::string iniFileName = rootFrame.packageName.empty() ? PACKAGE_FILENAME : rootFrame.packageName;
                    const PackageHeader packageHeader = getPackageHeaderFromIni(rootFrame.packagePath + iniFileName);

                    readListTranslations();
                    packageRootLayerTitle = listName(rootTranslations, packageHeader.title.empty() ? folderName : packageHeader.title);
                    if (!packageHeader.display_title.empty())
                        packageRootLayerTitle = packageHeader.display_title;
                    packageRootLayerVersion = packageHeader.version;
                    packageRootLayerColor   = packageHeader.color;
                    packageRootLayerName    = folderName;
                }

                jumpItemName = leaf.option;
                jumpItemValue.clear();
                jumpItemExactMatch = false;
                skipJumpReset.store(true, std::memory_order_release);

                nestedMenuCount = leaf.nestedLayer;
                inMainMenu.store(false, std::memory_order_release);

                // See detailed rationale above the edit that introduced this: clears the
                // "jump straight to the overlay 'open' launched" bookkeeping so a later page
                // swap to the Overlays tab respects normal mainMenuLeftItem/mainMenuRightItem
                // page memory instead of hijacking the cursor onto Sysmodules.
                lastOverlayFilename.clear();
                lastOverlayMode.clear();

                // Restore MainMenu's own left/right tab cursor memory (see the capture-side
                // comment in captureOpenReturnContext() for why this is necessary at all: this
                // is a fresh process, so without this these two would otherwise still be at
                // their default-constructed "" from process start, and the *other* tab from
                // whichever one this restore lands the user on would appear never-visited the
                // next time they swipe to it).
                mainMenuLeftItem  = restoreData.mainMenuLeftItem;
                mainMenuRightItem = restoreData.mainMenuRightItem;

                reopenSelectionItem = std::move(restoreData.selectionItem);

                const ReturnContext& rootLevel = restoreData.ancestors.empty() ? leaf : restoreData.ancestors.front();
                loadPackageTranslations(rootLevel.packagePath);

                // Single Page: backing out lands on this package's page (the root one's: packages)
                if (useSinglePage) {
                    currentMenu = (useInlinePackages && rootLevel.packagePath != PACKAGE_PATH) ? OVERLAYS_STR : PACKAGES_STR;
                    singlePageReturn = true;
                }
                return initially<PackageMenu>(leaf.packagePath, leaf.sectionName, leaf.currentPage,
                                               leaf.packageName, leaf.nestedLayer, leaf.pageHeader);
            }
        }

        // Check if a package was specified via command line
        if (!selectedPackage.empty()) {
            
            const std::string packageFilePath = PACKAGE_PATH + selectedPackage + "/";
            
            // Check if the package directory exists
            // A package made for the other console falls back to the main menu, where it is marked
            if (isDirectory(packageFilePath) &&
                systemMatches(getPackageHeaderFromIni(packageFilePath + PACKAGE_FILENAME).system)) {
                // GET PROPER PACKAGE TITLE AND VERSION (like main menu does)
                PackageHeader packageHeader = getPackageHeaderFromIni(packageFilePath + PACKAGE_FILENAME);
                
                // Apply version cleaning if needed (same logic as main menu)
                if (cleanVersionLabels) {
                    packageHeader.version = cleanVersionLabel(packageHeader.version);
                    removeQuotes(packageHeader.version);
                }
                
                // Final name (translated, as listed) and version (same logic as main menu)
                readListTranslations();
                const std::string assignedOverlayName = listName(rootTranslations, packageHeader.title.empty() ? selectedPackage : packageHeader.title);
                const std::string& assignedOverlayVersion = packageHeader.version;
                
                runPackageBootCommands(packageFilePath, selectedPackage);
                loadPackageTranslations(packageFilePath);
    
                // Set the necessary global variables with PROPER NAMES
                packageRootLayerTitle = assignedOverlayName;  // Use proper title
                packageRootLayerVersion = assignedOverlayVersion;  // Use proper version
                
                inMainMenu.store(false, std::memory_order_release);
                
                // Single Page: backing out lands on this package's page
                if (useSinglePage) {
                    currentMenu = useInlinePackages ? OVERLAYS_STR : PACKAGES_STR;
                    singlePageReturn = true;
                }
                // Return PackageMenu directly instead of MainMenu
                return initially<PackageMenu>(packageFilePath, "");
            } else {
                // Package not found, clear the selection and fall back to main menu
                selectedPackage.clear();
            }
        }
        if (firstBoot && tsl::notification && useStartupNotification) {
            tsl::notification->showNow("  "+ ((!reloadingBoot) ? ULTRAHAND_HAS_STARTED : ULTRAHAND_HAS_RESTARTED));
        }

        // Default behavior - load main menu
        return initially<MainMenu>();
    }
    
    
    /**
     * @brief Initializes essential services and resources.
     *
     * This function initializes essential services and resources required for the overlay to function properly.
     * It sets up file system mounts, initializes network services, and performs other necessary tasks.
     */
    virtual void initServices() override {
        tsl::overrideBackButton = true; // for properly overriding the always go back functionality of KEY_B

        // read commands from root package's boot_package.ini
        if (firstBoot) {
            if (!isFile(RELOADING_FLAG_FILEPATH)) {
                // Delete all pending notification jsons
                {
                    std::lock_guard<std::mutex> jsonLock(tsl::notificationJsonMutex);
                    deleteFileOrDirectoryByPattern(ult::NOTIFICATIONS_PATH + "*.notify");
                }
                
                // Load and execute "initial_boot" commands if they exist
                executeIniCommands(PACKAGE_PATH + BOOT_PACKAGE_FILENAME, "on-boot");
                
                const bool disableFuseReload = (parseValueFromIniSection(FUSE_DATA_INI_PATH, FUSE_STR, "disable_reload") == TRUE_STR);
                if (!disableFuseReload)
                    deleteFileOrDirectory(FUSE_DATA_INI_PATH);
            } else {
                reloadingBoot = true;
            }

            // For syncing ntp once per download
            if (!ult::isFile(NTP_SYNC_PENDING_FLAG_FILEPATH)) {
                FILE* file = std::fopen(NTP_SYNC_PENDING_FLAG_FILEPATH.c_str(), "w");
                if (file) {
                    std::fclose(file);
                }
            }
        }

        deleteFileOrDirectory(RELOADING_FLAG_FILEPATH);
        unpackDeviceInfo();
    }
    
    /**
     * @brief Exits and cleans up services and resources.
     *
     * This function is responsible for exiting and cleaning up services and resources
     * when the overlay is no longer in use. It should release any allocated resources and
     * properly shut down services to avoid memory leaks.
     */
    virtual void exitServices() override {
        closeInterpreterThread(); // just in case ¯\_(ツ)_/¯
        if (homeOnExitNs) pressHomePad(homePad, homeOnExitNs);  // Home Shortcut

        if (rootExitDue && (exitingUltrahand.load(acquire) || pendingExitPackage.load(acquire)))
            executeIniCommands(PACKAGE_PATH + EXIT_PACKAGE_FILENAME, "exit");
        pendingExitPackage.store(false, std::memory_order_release); // consumed

        curl_global_cleanup(); // safe cleanup
    }
    
};



/**
 * @brief The entry point of the application.
 *
 * This function serves as the entry point for the application. It takes command-line arguments,
 * initializes necessary services, and starts the main loop of the overlay. The `argc` parameter
 * represents the number of command-line arguments, and `argv` is an array of C-style strings
 * containing the actual arguments.
 *
 * @param argc The number of command-line arguments.
 * @param argv An array of C-style strings representing command-line arguments.
 * @return The application's exit code.
 */
int main(int argc, char* argv[]) {
    ult::openCommandInvokedCallback = captureOpenReturnContext;

    for (u8 arg = 0; arg < argc; arg++) {
        if (argv[arg][0] != '-') continue;
        
        if (strcmp(argv[arg], "--package") == 0 && arg + 1 < argc) {
            selectedPackage.clear();
            selectedPackage.reserve(64);
            
            for (u8 nextArg = arg + 1; nextArg < argc && argv[nextArg][0] != '-'; nextArg++) {
                if (!selectedPackage.empty()) selectedPackage += ' ';
                selectedPackage += argv[nextArg];
                arg = nextArg;
            }
        } else if (strcmp(argv[arg], "--comboReturnFrom") == 0 && arg + 1 < argc) {
            isComboReturnFrom = true;
            comboReturnOverlayFilename = argv[++arg];
        } else if (strcmp(argv[arg], "--comboReturnPackage") == 0 && arg + 1 < argc) {
            isComboReturnPackage = true;
            comboReturnPackageName.clear();
            for (u8 nextArg = arg + 1; nextArg < argc && argv[nextArg][0] != '-'; nextArg++) {
                if (!comboReturnPackageName.empty()) comboReturnPackageName += ' ';
                comboReturnPackageName += argv[nextArg];
                arg = nextArg;
            }
        }
    }
    return tsl::loop<Overlay, tsl::impl::LaunchFlags::None>(argc, argv);
}