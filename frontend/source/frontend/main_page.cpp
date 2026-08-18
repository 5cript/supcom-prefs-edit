#include <frontend/main_page.hpp>

#include "rpc_api.hpp"

#include <shared/prefs_diff_dto.hpp>

#include <nui/frontend/elements.hpp>
#include <nui/frontend/elements/nil.hpp>
#include <nui/frontend/attributes.hpp>
#include <nui/frontend/api/console.hpp>
#include <nui/frontend/filesystem/file_dialog.hpp>
#include <nui/event_system/observed_value.hpp>
#include <nui/event_system/event_context.hpp>

#include <algorithm>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using spe::dto::DiffEntry;
using spe::dto::DiffKind;
using spe::dto::DiffResult;
using spe::dto::Operation;
using spe::dto::OpType;
using spe::dto::Section;
using spe::dto::Side;

namespace
{
    const char* kindClass(DiffKind k)
    {
        switch (k)
        {
            case DiffKind::OnlyInA:
                return "only-a";
            case DiffKind::OnlyInB:
                return "only-b";
            case DiffKind::Changed:
                return "changed";
        }
        return "";
    }

    bool sameTarget(Operation const& o, Section s, std::string const& k)
    {
        return o.section == s && o.key == k;
    }
    bool sameOp(Operation const& a, Operation const& b)
    {
        return a.section == b.section && a.key == b.key && a.type == b.type && a.source == b.source &&
            a.bothSides == b.bothSides;
    }

    // Colors are stored as "aarrggbb". CSS wants "#rrggbbaa".
    bool isColorHex(std::string const& v)
    {
        return v.size() == 8 &&
            v.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos;
    }
    std::string cssColor(std::string const& argb)
    {
        return "#" + argb.substr(2, 6) + argb.substr(0, 2);
    }
}

struct MainPage::Implementation
{
    // 0 = Diff tab, 1 = Reorder tab.
    Nui::Observed<int> tab{0};

    // ---- Path bar state (mirrors config.json) ----
    // These hold the paths as *stored*, i.e. a leading "~" is still a "~".
    Nui::Observed<std::string> cfgPathA{};
    Nui::Observed<std::string> cfgPathB{};
    Nui::Observed<std::string> cfgModsDir{};
    Nui::Observed<std::string> cfgStatus{};

    // ---- Diff tab state ----
    Nui::Observed<bool> loading{false};
    Nui::Observed<std::string> pathA{};
    Nui::Observed<std::string> pathB{};
    Nui::Observed<std::string> error{};
    Nui::Observed<std::string> commitStatus{};
    Nui::Observed<std::vector<DiffEntry>> keybinds{};
    Nui::Observed<std::vector<DiffEntry>> grid{};
    Nui::Observed<std::vector<DiffEntry>> factory{};
    Nui::Observed<std::vector<DiffEntry>> keyActions{};
    Nui::Observed<std::vector<DiffEntry>> colors{};
    Nui::Observed<std::vector<DiffEntry>> gameOptions{};
    Nui::Observed<std::vector<DiffEntry>> modDiff{};
    Nui::Observed<std::vector<Operation>> operations{};

    // ---- Mods tab state ----
    Nui::Observed<int> modsSide{1}; // default to B (the live game prefs)
    Nui::Observed<std::string> modsPath{};
    Nui::Observed<std::string> modsDir{};
    Nui::Observed<std::string> modsError{};
    Nui::Observed<std::string> modsStatus{};
    Nui::Observed<std::vector<spe::dto::ModInfo>> mods{};

    // ---- Reorder tab state ----
    Nui::Observed<int> reorderSide{1}; // default to B (the live game prefs)
    Nui::Observed<std::string> reorderPath{};
    Nui::Observed<std::string> reorderError{};
    Nui::Observed<std::string> reorderStatus{};
    Nui::Observed<std::vector<std::string>> orderGrid{};
    Nui::Observed<std::vector<std::string>> orderFactory{};
    // Transient drag state (not reactive).
    int dragSection{-1};
    int dragIndex{-1};

    // ===== Path bar =====
    void loadConfig()
    {
        spe::rpc::loadConfig([this](spe::dto::PathConfig config) {
            if (config.ok)
            {
                cfgPathA = config.prefsPathA;
                cfgPathB = config.prefsPathB;
                cfgModsDir = config.modsDir;
                cfgStatus = std::string{};
            }
            else
            {
                cfgStatus = std::string{"could not read config: "} + config.error;
            }
            Nui::globalEventContext.executeActiveEventsImmediately();
        });
    }

    // Writes the three observed paths back to config.json. `onSaved` runs only on
    // success -- it is what re-reads the (now different) files.
    void saveConfig(std::string status, std::function<void()> onSaved)
    {
        spe::dto::PathConfig config;
        config.prefsPathA = cfgPathA.value();
        config.prefsPathB = cfgPathB.value();
        config.modsDir = cfgModsDir.value();

        spe::rpc::saveConfig(config, [this, status = std::move(status), onSaved = std::move(onSaved)](
                                         spe::dto::PathConfig stored) {
            if (stored.ok)
            {
                cfgStatus = status;
                if (onSaved)
                    onSaved();
            }
            else
            {
                cfgStatus = std::string{"could not save config: "} + stored.error;
            }
            Nui::globalEventContext.executeActiveEventsImmediately();
        });
    }

    // A stored path may start with "~", which the native dialogs do not expand --
    // in that case simply open wherever the dialog would open by default.
    static std::optional<std::filesystem::path> dialogStartPath(std::string const& stored)
    {
        if (stored.empty() || stored.front() == '~')
            return std::nullopt;
        return std::filesystem::path{stored};
    }

    void pickPrefsFile(Nui::Observed<std::string>& target, std::string title, std::function<void()> onPicked)
    {
        Nui::FileDialog::OpenDialogOptions options;
        options.title = std::move(title);
        options.defaultPath = dialogStartPath(target.value());
        options.filters = {
            Nui::FileDialog::Filter{"Game.prefs", {"*.prefs"}},
            Nui::FileDialog::Filter{"All files", {"*"}},
        };

        Nui::FileDialog::showOpenDialog(
            options,
            [this, &target, onPicked = std::move(onPicked)](
                std::optional<std::vector<std::filesystem::path>> picked) {
                if (!picked || picked->empty())
                    return; // cancelled
                target = picked->front().string();
                saveConfig("paths saved", onPicked);
            });
    }

    void pickModsDir(std::function<void()> onPicked)
    {
        Nui::FileDialog::DirectoryDialogOptions options;
        options.title = std::string{"Select the mods directory"};
        options.defaultPath = dialogStartPath(cfgModsDir.value());

        Nui::FileDialog::showDirectoryDialog(
            options,
            [this, onPicked = std::move(onPicked)](std::optional<std::vector<std::filesystem::path>> picked) {
                if (!picked || picked->empty())
                    return; // cancelled
                cfgModsDir = picked->front().string();
                saveConfig("paths saved", onPicked);
            });
    }

    // One row of the path bar: caption, editable path, and a dialog button.
    Nui::ElementRenderer pathRow(
        std::string caption,
        char const* accentClass,
        Nui::Observed<std::string>& value,
        std::function<void()> browse,
        std::function<void()> apply)
    {
        using namespace Nui::Elements;
        using namespace Nui::Attributes;
        using Nui::Elements::button;
        using Nui::Elements::div;
        using Nui::Elements::input;
        using Nui::Elements::span;

        return div{class_ = std::string{"path-row "} + accentClass}(
            span{class_ = "path-label"}(std::move(caption)),
            input{
                class_ = "path-input",
                type = "text",
                spellCheck = "false",
                // A property, not an attribute: the attribute is only the
                // *initial* value and would stop tracking after the first edit.
                "value"_prop = value,
                // Fires on blur / enter, so typing a path by hand also works.
                onChange =
                    [&value, apply](Nui::val event) {
                        value = event["target"]["value"].as<std::string>();
                        apply();
                    },
            }(),
            button{
                class_ = "opbtn path-browse",
                Nui::Attributes::title = "pick this path",
                onClick = [browse = std::move(browse)](Nui::val) { browse(); },
            }("..."));
    }

    // ===== Diff: staging =====
    void toggleOp(Operation op)
    {
        auto ops = operations.value();
        const auto it = std::find_if(
            ops.begin(), ops.end(), [&](Operation const& o) { return sameTarget(o, op.section, op.key); });
        if (it != ops.end())
        {
            if (sameOp(*it, op))
                ops.erase(it);
            else
                *it = op;
        }
        else
        {
            ops.push_back(op);
        }
        operations = std::move(ops);
    }

    // Stages a copy of every entry that exists on `from` (used by the section
    // "copy all" buttons -- syncing 50 game options one row at a time is no fun).
    void stageAll(std::vector<DiffEntry> const& entries, Side from)
    {
        auto ops = operations.value();
        for (auto const& e : entries)
        {
            const bool present =
                (from == Side::A) ? (e.kind != DiffKind::OnlyInB) : (e.kind != DiffKind::OnlyInA);
            if (!present)
                continue;

            const Operation op{e.section, e.key, OpType::Copy, from, false};
            const auto it = std::find_if(
                ops.begin(), ops.end(), [&](Operation const& o) { return sameTarget(o, op.section, op.key); });
            if (it != ops.end())
                *it = op;
            else
                ops.push_back(op);
        }
        operations = std::move(ops);
    }

    void clearSection(Section section)
    {
        auto ops = operations.value();
        std::erase_if(ops, [section](Operation const& o) { return o.section == section; });
        operations = std::move(ops);
    }

    bool isActive(std::vector<Operation> const& ops, Operation const& op) const
    {
        return std::any_of(ops.begin(), ops.end(), [&](Operation const& o) { return sameOp(o, op); });
    }
    bool hasOp(std::vector<Operation> const& ops, Section s, std::string const& k) const
    {
        return std::any_of(ops.begin(), ops.end(), [&](Operation const& o) { return sameTarget(o, s, k); });
    }

    Nui::ElementRenderer opButton(std::string label, std::string tooltip, Operation op)
    {
        using namespace Nui::Elements;
        using namespace Nui::Attributes;
        using Nui::Elements::button;

        return button{
            class_ = Nui::observe(operations).generate(
                [this, op](auto const& ops) { return std::string{"opbtn"} + (isActive(ops, op) ? " active" : ""); }),
            Nui::Attributes::title = std::move(tooltip),
            onClick = [this, op](Nui::val) { toggleOp(op); },
        }(std::move(label));
    }

    // One side's value. Colors get an actual swatch next to their hex, which is
    // the whole point of comparing them visually.
    Nui::ElementRenderer valueCell(char const* cls, Section section, std::string const& value)
    {
        using namespace Nui::Elements;
        using namespace Nui::Attributes;
        using Nui::Elements::div;
        using Nui::Elements::span;

        if (section == Section::Colors && isColorHex(value))
        {
            return div{class_ = cls}(
                span{class_ = "swatch"}(span{class_ = "swatch-fill", style = "background:" + cssColor(value)}()),
                span{}(value));
        }
        return div{class_ = cls}(value);
    }

    Nui::ElementRenderer renderRow(DiffEntry const& e)
    {
        using namespace Nui::Elements;
        using namespace Nui::Attributes;
        using Nui::Elements::div;

        const Section section = e.section;
        const std::string key = e.key;
        const DiffKind kind = e.kind;
        const bool hasA = (kind == DiffKind::OnlyInA || kind == DiffKind::Changed);
        const bool hasB = (kind == DiffKind::OnlyInB || kind == DiffKind::Changed);

        Nui::ElementRenderer copyToB =
            hasA ? opButton(">", "copy A to B", Operation{section, key, OpType::Copy, Side::A, false}) : Nui::nil();
        Nui::ElementRenderer copyToA =
            hasB ? opButton("<", "copy B to A", Operation{section, key, OpType::Copy, Side::B, false}) : Nui::nil();

        Operation removeOp{section, key, OpType::Remove, Side::A, false};
        std::string removeTip = "remove from A";
        if (kind == DiffKind::OnlyInB)
        {
            removeOp.source = Side::B;
            removeTip = "remove from B";
        }
        else if (kind == DiffKind::Changed)
        {
            removeOp.bothSides = true;
            removeTip = "remove from both";
        }
        Nui::ElementRenderer removeBtn = opButton("x", std::move(removeTip), removeOp);

        // The uid of a mod means nothing to a human; show its name and keep the
        // uid as the small print underneath.
        const bool hasLabel = !e.label.empty();
        Nui::ElementRenderer keyLine = div{class_ = "keyname"}(hasLabel ? e.label : key);
        Nui::ElementRenderer subKeyLine =
            hasLabel ? Nui::ElementRenderer{div{class_ = "keysub"}(key)} : Nui::ElementRenderer{Nui::nil()};

        return div{
            class_ = Nui::observe(operations).generate([this, section, key, kind](auto const& ops) {
                return std::string{"row "} + kindClass(kind) + (hasOp(ops, section, key) ? " pending" : "");
            }),
        }(valueCell("cell cell-a", section, e.valueA),
          div{class_ = "cell cell-key"}(
              std::move(keyLine), std::move(subKeyLine),
              div{class_ = "ops"}(std::move(copyToB), std::move(copyToA), std::move(removeBtn))),
          valueCell("cell cell-b", section, e.valueB));
    }

    Nui::ElementRenderer diffSection(std::string title, Section section,
                                     Nui::Observed<std::vector<DiffEntry>>& entries)
    {
        using namespace Nui::Elements;
        using namespace Nui::Attributes;
        using Nui::Elements::button;
        using Nui::Elements::div;
        using Nui::Elements::span;

        auto* entriesPtr = &entries;

        return div{class_ = "section"}(
            div{class_ = "section-header"}(
                span{}(std::move(title)),
                span{class_ = "section-count"}(
                    Nui::observe(entries),
                    [entriesPtr]() -> Nui::ElementRenderer {
                        using Nui::Elements::span;
                        const auto n = entriesPtr->value().size();
                        return span{}(n == 0 ? std::string{"in sync"} : std::to_string(n) + " differing");
                    }),
                div{class_ = "section-actions"}(
                    button{
                        class_ = "opbtn",
                        Nui::Attributes::title = "stage a copy of every A value in this section",
                        onClick = [this, entriesPtr](Nui::val) { stageAll(entriesPtr->value(), Side::A); },
                    }("all >"),
                    button{
                        class_ = "opbtn",
                        Nui::Attributes::title = "stage a copy of every B value in this section",
                        onClick = [this, entriesPtr](Nui::val) { stageAll(entriesPtr->value(), Side::B); },
                    }("< all"),
                    button{
                        class_ = "opbtn",
                        Nui::Attributes::title = "unstage everything in this section",
                        onClick = [this, section](Nui::val) { clearSection(section); },
                    }("clear"))),
            div{class_ = "section-grid"}(
                Nui::range(entries),
                [this](long long, DiffEntry const& e) -> Nui::ElementRenderer { return renderRow(e); }));
    }

    // ===== Mods tab =====
    void toggleMod(std::string const& uid)
    {
        auto list = mods.value();
        for (auto& m : list)
        {
            if (m.uid == uid)
            {
                m.enabled = !m.enabled;
                break;
            }
        }
        mods = std::move(list);
    }

    Nui::ElementRenderer modRow(spe::dto::ModInfo const& m)
    {
        using namespace Nui::Elements;
        using namespace Nui::Attributes;
        using Nui::Elements::div;
        using Nui::Elements::span;

        const std::string uid = m.uid;

        std::string meta;
        if (!m.author.empty())
            meta += "by " + m.author;
        if (m.version != 0)
            meta += (meta.empty() ? "" : "  ") + std::string{"v"} + std::to_string(m.version);
        if (m.uiOnly)
            meta += (meta.empty() ? "" : "  ") + std::string{"UI only"};

        std::string rowClass = "mod-row";
        if (m.enabled)
            rowClass += " on";
        if (!m.installed)
            rowClass += " missing";

        return div{
            class_ = rowClass,
            onClick = [this, uid](Nui::val) { toggleMod(uid); },
        }(div{class_ = "mod-check"}(m.enabled ? "x" : ""),
          div{class_ = "mod-text"}(
              div{class_ = "mod-name"}(m.name),
              div{class_ = "mod-meta"}(meta),
              div{class_ = "mod-uid"}(m.installed ? uid : uid + "  (not installed here)")));
    }

    void loadMods()
    {
        modsStatus = std::string{};
        spe::rpc::loadMods(modsSide.value(), [this](spe::dto::ModSet set) {
            modsPath = set.path;
            modsDir = set.modsDir;
            modsError = set.ok ? std::string{} : set.error;
            mods = std::move(set.mods);
            Nui::globalEventContext.executeActiveEventsImmediately();
        });
    }

    void commitMods()
    {
        const auto loaded = mods.value();
        if (loaded.empty())
        {
            // Nothing loaded means nothing to save -- writing here would clear
            // active_mods outright.
            modsStatus = std::string{"nothing loaded -- press Reload first"};
            Nui::globalEventContext.executeActiveEventsImmediately();
            return;
        }

        spe::dto::ModApplyRequest req;
        req.side = (modsSide.value() == 0) ? Side::A : Side::B;
        for (auto const& m : loaded)
        {
            if (m.enabled)
                req.enabled.push_back(m.uid);
        }
        // The list is loaded, so "no mods enabled" is a real choice, not an
        // accident: let the backend accept the empty write.
        req.allowEmpty = true;

        modsStatus = std::string{"committing..."};
        Nui::globalEventContext.executeActiveEventsImmediately();

        spe::rpc::applyMods(req, [this](spe::dto::CommitResult r) {
            if (r.ok)
            {
                modsStatus = r.filesWritten.empty()
                    ? std::string{"no change (already matched)"}
                    : std::string{"saved + backed up ("} + std::to_string(r.backupsCreated.size()) + ")";
                loadMods();
            }
            else
            {
                modsStatus = std::string{"failed: "} + r.error;
                Nui::globalEventContext.executeActiveEventsImmediately();
            }
        });
    }

    // ===== Reorder: drag and drop =====
    void moveItem(int section, int from, int to)
    {
        if (from < 0 || to < 0 || from == to)
            return;
        auto& obs = (section == static_cast<int>(Section::GridTemplates)) ? orderGrid : orderFactory;
        auto v = obs.value();
        if (from >= static_cast<int>(v.size()) || to >= static_cast<int>(v.size()))
            return;
        std::string item = v[static_cast<std::size_t>(from)];
        v.erase(v.begin() + from);
        v.insert(v.begin() + to, std::move(item));
        obs = std::move(v);
    }

    Nui::ElementRenderer reorderList(std::string title, int section, Nui::Observed<std::vector<std::string>>& names)
    {
        using namespace Nui::Elements;
        using namespace Nui::Attributes;
        using Nui::Elements::div;

        return div{class_ = "section"}(
            div{class_ = "section-header"}(std::move(title)),
            div{class_ = "reorder-list"}(
                Nui::range(names),
                [this, section](long long i, std::string const& name) -> Nui::ElementRenderer {
                    using namespace Nui::Elements;
                    using namespace Nui::Attributes;
                    using Nui::Elements::div;
                    const int idx = static_cast<int>(i);
                    return div{
                        class_ = "reorder-row",
                        draggable = "true",
                        onDragStart =
                            [this, section, idx](Nui::val e) {
                                dragSection = section;
                                dragIndex = idx;
                                // WebKitGTK only allows a drop if dragstart sets transfer data.
                                auto dt = e["dataTransfer"];
                                if (!dt.isUndefined() && !dt.isNull())
                                {
                                    dt.call<void>("setData", std::string{"text/plain"}, std::to_string(idx));
                                    dt.set("effectAllowed", std::string{"move"});
                                }
                            },
                        onDragOver =
                            [](Nui::val e) {
                                e.call<void>("preventDefault");
                                auto dt = e["dataTransfer"];
                                if (!dt.isUndefined() && !dt.isNull())
                                    dt.set("dropEffect", std::string{"move"});
                            },
                        onDrop =
                            [this, section, idx](Nui::val e) {
                                e.call<void>("preventDefault");
                                if (dragSection == section)
                                    moveItem(section, dragIndex, idx);
                            },
                    }(div{class_ = "drag-handle"}(":::"), div{class_ = "reorder-name"}(name));
                }));
    }

    void loadReorder()
    {
        reorderStatus = std::string{};
        spe::rpc::loadTemplates(reorderSide.value(), [this](spe::dto::TemplateSet set) {
            reorderPath = set.path;
            reorderError = set.ok ? std::string{} : set.error;
            std::vector<std::string> g, f;
            for (auto& s : set.sections)
            {
                if (s.section == Section::GridTemplates)
                    g = std::move(s.names);
                else if (s.section == Section::FactoryTemplates)
                    f = std::move(s.names);
            }
            orderGrid = std::move(g);
            orderFactory = std::move(f);
            Nui::globalEventContext.executeActiveEventsImmediately();
        });
    }

    void commitReorder()
    {
        spe::dto::ReorderRequest req;
        req.side = (reorderSide.value() == 0) ? Side::A : Side::B;
        req.sections = {
            {Section::GridTemplates, orderGrid.value()},
            {Section::FactoryTemplates, orderFactory.value()},
        };
        reorderStatus = std::string{"committing..."};
        Nui::globalEventContext.executeActiveEventsImmediately();

        spe::rpc::reorderTemplates(req, [this](spe::dto::CommitResult r) {
            if (r.ok)
            {
                reorderStatus = r.filesWritten.empty()
                    ? std::string{"no change (order already matched)"}
                    : std::string{"reordered + backed up ("} + std::to_string(r.backupsCreated.size()) + ")";
                loadReorder();
            }
            else
            {
                reorderStatus = std::string{"failed: "} + r.error;
                Nui::globalEventContext.executeActiveEventsImmediately();
            }
        });
    }
};

MainPage::MainPage()
    : impl_{std::make_unique<Implementation>()}
{
}
MainPage::~MainPage() = default;
MainPage::MainPage(MainPage&&) = default;
MainPage& MainPage::operator=(MainPage&&) = default;

namespace
{
    // Helpers that need the impl are defined as free renderers using lambdas in render().
}

Nui::ElementRenderer MainPage::render()
{
    using namespace Nui::Elements;
    using namespace Nui::Attributes;
    using Nui::Elements::div;

    auto tabButton = [this](std::string label, int idx) -> Nui::ElementRenderer {
        using namespace Nui::Elements;
        using namespace Nui::Attributes;
        using Nui::Elements::button;
        return button{
            class_ = Nui::observe(impl_->tab).generate(
                [this, idx](int t) { return std::string{"tab-btn"} + (t == idx ? " active" : ""); }),
            onClick =
                [this, idx](Nui::val) {
                    impl_->tab = idx;
                    if (idx == 1 && impl_->mods.value().empty())
                        impl_->loadMods();
                    if (idx == 2 && impl_->orderGrid.value().empty() && impl_->orderFactory.value().empty())
                        impl_->loadReorder();
                },
        }(std::move(label));
    };

    auto paneStyle = [this](int idx) {
        return Nui::observe(impl_->tab).generate(
            [idx](int t) { return std::string{"display:"} + (t == idx ? "flex" : "none"); });
    };

    auto sideButton = [this](std::string label, int side) -> Nui::ElementRenderer {
        using namespace Nui::Elements;
        using namespace Nui::Attributes;
        using Nui::Elements::button;
        return button{
            class_ = Nui::observe(impl_->reorderSide).generate(
                [this, side](int s) { return std::string{"side-btn"} + (s == side ? " active" : ""); }),
            onClick =
                [this, side](Nui::val) {
                    impl_->reorderSide = side;
                    impl_->loadReorder();
                },
        }(std::move(label));
    };

    // Re-reads everything that depends on the configured paths. The lazy tabs are
    // only refreshed if they had been opened -- otherwise they stay unloaded.
    auto refreshForNewPaths = [this]() {
        reload();
        if (!impl_->mods.value().empty())
            impl_->loadMods();
        if (!impl_->orderGrid.value().empty() || !impl_->orderFactory.value().empty())
            impl_->loadReorder();
    };

    auto applyPaths = [this, refreshForNewPaths]() {
        impl_->saveConfig("paths saved", refreshForNewPaths);
    };

    auto modsSideButton = [this](std::string label, int side) -> Nui::ElementRenderer {
        using namespace Nui::Elements;
        using namespace Nui::Attributes;
        using Nui::Elements::button;
        return button{
            class_ = Nui::observe(impl_->modsSide).generate(
                [this, side](int s) { return std::string{"side-btn"} + (s == side ? " active" : ""); }),
            onClick =
                [this, side](Nui::val) {
                    impl_->modsSide = side;
                    impl_->loadMods();
                },
        }(std::move(label));
    };

    return body{}(div{class_ = "page"}(
        // ---- Path bar: which files everything below operates on ----
        div{class_ = "path-bar"}(
            impl_->pathRow(
                "Game.prefs A",
                "path-a",
                impl_->cfgPathA,
                [this, refreshForNewPaths]() {
                    impl_->pickPrefsFile(impl_->cfgPathA, "Select Game.prefs (A)", refreshForNewPaths);
                },
                applyPaths),
            impl_->pathRow(
                "Game.prefs B",
                "path-b",
                impl_->cfgPathB,
                [this, refreshForNewPaths]() {
                    impl_->pickPrefsFile(impl_->cfgPathB, "Select Game.prefs (B)", refreshForNewPaths);
                },
                applyPaths),
            impl_->pathRow(
                "Mods folder",
                "path-mods",
                impl_->cfgModsDir,
                [this, refreshForNewPaths]() { impl_->pickModsDir(refreshForNewPaths); },
                applyPaths),
            div{class_ = "path-status"}(impl_->cfgStatus)),

        // Tab bar
        div{class_ = "tabs"}(tabButton("Diff", 0), tabButton("Mods", 1), tabButton("Reorder", 2)),

        // ---- Diff pane ----
        div{class_ = "pane", style = paneStyle(0)}(
            div{class_ = "toolbar"}(
                button{class_ = "btn", onClick = [this](Nui::val) { reload(); }}("Reload"),
                button{
                    class_ = "btn btn-commit",
                    disabled = Nui::observe(impl_->operations).generate(
                        [](auto const& ops) -> std::optional<bool> {
                            return ops.empty() ? std::optional<bool>{true} : std::nullopt;
                        }),
                    onClick = [this](Nui::val) { commit(); },
                }("Commit"),
                div{class_ = "status"}(
                    Nui::observe(impl_->operations),
                    [this]() -> Nui::ElementRenderer {
                        using Nui::Elements::div;
                        const auto n = impl_->operations.value().size();
                        return div{}(n == 0 ? std::string{"no changes staged"}
                                            : std::to_string(n) + " change(s) staged");
                    }),
                div{class_ = "status"}(impl_->commitStatus)),
            div{}(
                Nui::observe(impl_->error),
                [this]() -> Nui::ElementRenderer {
                    using Nui::Elements::div;
                    if (impl_->error.value().empty())
                        return Nui::nil();
                    return div{class_ = "error-banner"}(impl_->error.value());
                }),
            div{class_ = "paths"}(
                div{class_ = "path path-a"}(impl_->pathA), div{class_ = "path path-b"}(impl_->pathB)),
            div{class_ = "content"}(
                impl_->diffSection("Keybinds", Section::Keybinds, impl_->keybinds),
                impl_->diffSection("Key Actions (mod-defined actions keybinds point at)", Section::KeyActions,
                                   impl_->keyActions),
                impl_->diffSection("Team Colors", Section::Colors, impl_->colors),
                impl_->diffSection("Game Options", Section::GameOptions, impl_->gameOptions),
                impl_->diffSection("Active Mods", Section::Mods, impl_->modDiff),
                impl_->diffSection("Build Templates", Section::GridTemplates, impl_->grid),
                impl_->diffSection("Build Templates (factory)", Section::FactoryTemplates, impl_->factory))),

        // ---- Mods pane ----
        div{class_ = "pane", style = paneStyle(1)}(
            div{class_ = "toolbar"}(
                div{class_ = "side-select"}(modsSideButton("File A", 0), modsSideButton("File B", 1)),
                button{class_ = "btn", onClick = [this](Nui::val) { impl_->loadMods(); }}("Reload"),
                button{
                    class_ = "btn btn-commit",
                    onClick = [this](Nui::val) { impl_->commitMods(); },
                }("Save Mods"),
                div{class_ = "status"}(impl_->modsStatus)),
            div{class_ = "paths"}(
                div{class_ = "path"}(impl_->modsPath), div{class_ = "path"}(impl_->modsDir)),
            div{}(
                Nui::observe(impl_->modsError),
                [this]() -> Nui::ElementRenderer {
                    using Nui::Elements::div;
                    if (impl_->modsError.value().empty())
                        return Nui::nil();
                    return div{class_ = "error-banner"}(impl_->modsError.value());
                }),
            div{class_ = "content"}(
                div{class_ = "reorder-hint"}(
                    "Click a mod to toggle it. 'Save Mods' rewrites active_mods in the selected file (with backup)."),
                div{class_ = "mod-list"}(
                    Nui::range(impl_->mods),
                    [this](long long, spe::dto::ModInfo const& m) -> Nui::ElementRenderer {
                        return impl_->modRow(m);
                    }))),

        // ---- Reorder pane ----
        div{class_ = "pane", style = paneStyle(2)}(
            div{class_ = "toolbar"}(
                div{class_ = "side-select"}(sideButton("File A", 0), sideButton("File B", 1)),
                button{class_ = "btn", onClick = [this](Nui::val) { impl_->loadReorder(); }}("Reload"),
                button{
                    class_ = "btn btn-commit",
                    onClick = [this](Nui::val) { impl_->commitReorder(); },
                }("Commit Order"),
                div{class_ = "status"}(impl_->reorderStatus)),
            div{class_ = "paths"}(div{class_ = "path"}(impl_->reorderPath)),
            div{}(
                Nui::observe(impl_->reorderError),
                [this]() -> Nui::ElementRenderer {
                    using Nui::Elements::div;
                    if (impl_->reorderError.value().empty())
                        return Nui::nil();
                    return div{class_ = "error-banner"}(impl_->reorderError.value());
                }),
            div{class_ = "content"}(
                div{class_ = "reorder-hint"}("Drag rows to reorder. 'Commit Order' rewrites the file (with backup)."),
                impl_->reorderList("Build Templates", static_cast<int>(Section::GridTemplates), impl_->orderGrid),
                impl_->reorderList(
                    "Build Templates (factory)", static_cast<int>(Section::FactoryTemplates), impl_->orderFactory)))));
}

void MainPage::loadPaths()
{
    impl_->loadConfig();
}

void MainPage::reload()
{
    impl_->loading = true;
    impl_->commitStatus = std::string{};
    Nui::globalEventContext.executeActiveEventsImmediately();

    spe::rpc::loadDiff([this](DiffResult r) {
        impl_->loading = false;
        impl_->error = r.ok ? std::string{} : r.error;
        impl_->pathA = r.pathA;
        impl_->pathB = r.pathB;
        impl_->operations = std::vector<Operation>{};

        std::vector<DiffEntry> kb, gridEntries, fac, actions, cols, opts, modEntries;
        for (auto& s : r.sections)
        {
            switch (s.section)
            {
                case Section::Keybinds:
                    kb = std::move(s.entries);
                    break;
                case Section::GridTemplates:
                    gridEntries = std::move(s.entries);
                    break;
                case Section::FactoryTemplates:
                    fac = std::move(s.entries);
                    break;
                case Section::KeyActions:
                    actions = std::move(s.entries);
                    break;
                case Section::Colors:
                    cols = std::move(s.entries);
                    break;
                case Section::GameOptions:
                    opts = std::move(s.entries);
                    break;
                case Section::Mods:
                    modEntries = std::move(s.entries);
                    break;
            }
        }
        impl_->keybinds = std::move(kb);
        impl_->grid = std::move(gridEntries);
        impl_->factory = std::move(fac);
        impl_->keyActions = std::move(actions);
        impl_->colors = std::move(cols);
        impl_->gameOptions = std::move(opts);
        impl_->modDiff = std::move(modEntries);

        Nui::globalEventContext.executeActiveEventsImmediately();
    });
}

void MainPage::commit()
{
    const auto ops = impl_->operations.value();
    if (ops.empty())
        return;

    impl_->commitStatus = std::string{"committing..."};
    Nui::globalEventContext.executeActiveEventsImmediately();

    spe::rpc::commit(ops, [this](spe::dto::CommitResult r) {
        if (r.ok)
        {
            impl_->commitStatus =
                std::string{"committed: "} + std::to_string(r.filesWritten.size()) + " file(s), " +
                std::to_string(r.backupsCreated.size()) + " backup(s)";
            reload();
        }
        else
        {
            impl_->commitStatus = std::string{"commit failed: "} + r.error;
            Nui::globalEventContext.executeActiveEventsImmediately();
        }
    });
}
