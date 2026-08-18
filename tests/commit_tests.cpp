#include "config.hpp"
#include "diff.hpp"
#include "prefs.hpp"
#include "prefs_writer.hpp"

#include <shared/prefs_diff_dto.hpp>

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace spe::dto;

namespace
{
    // --- Fixtures: two minimal but realistic Game.prefs files -------------
    // A has: KeyAOnly, KeyShared, KeyDiff(=act_a); grid GridOnlyA; factory FacOnlyA.
    // B has: KeyBOnly, KeyShared, KeyDiff(=act_b); grid GridOnlyB; NO factory.
    // Both carry an unrelated `Options` global to prove it is preserved.
    const char* fixtureA()
    {
        return R"(Options = {
    sound = 1,
    nickname = "tester",
}
profile = {
    current = 1,
    profiles = {
        {
            UserKeyMap = {
                KeyAOnly = "act_a_only",
                KeyShared = "act_shared",
                KeyDiff = "act_a",
            },
            build_templates = {
                {
                    templateData = { 2, 2, { "unitA", 111, 0, 0 } },
                    name = "GridOnlyA",
                    icon = "unitA",
                },
            },
            build_templates_factory = {
                {
                    templateData = { { id = "fxA", count = 3 } },
                    name = "FacOnlyA",
                    icon = "fxA",
                },
            },
            UserKeyActions = {
                ActAOnly = {
                    category = "Mod X",
                    action = "UI_Lua doThing",
                    order = 7,
                },
            },
            teamColorSettings = {
                autoEnable = true,
                colors = {
                    Allies = { "ffaaaaaa", "ffbbbbbb" },
                    Player = { "ff112233" },
                },
            },
            options = {
                vsync = 0,
                master_volume = 16,
                only_in_a = 1,
            },
        },
    },
}
active_mods = {
    ["mod-a"] = true,
    ["mod-shared"] = true,
}
)";
    }

    const char* fixtureB()
    {
        return R"(Options = {
    sound = 0,
    nickname = "other",
}
profile = {
    current = 1,
    profiles = {
        {
            UserKeyMap = {
                KeyBOnly = "act_b_only",
                KeyShared = "act_shared",
                KeyDiff = "act_b",
            },
            build_templates = {
                {
                    templateData = { 2, 2, { "unitB", 222, 0, 0 } },
                    name = "GridOnlyB",
                    icon = "unitB",
                },
            },
            options = {
                vsync = 1,
                master_volume = 40,
            },
        },
    },
}
active_mods = {
    ["mod-b"] = true,
    ["mod-shared"] = true,
}
)";
    }

    struct Tmpl
    {
        std::string icon;
        std::vector<std::string> parts;
        bool operator==(Tmpl const& o) const { return icon == o.icon && parts == o.parts; }
    };

    class CommitTest : public ::testing::Test
    {
      protected:
        fs::path dir;

        void SetUp() override
        {
            const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
            dir = fs::path(::testing::TempDir()) / "spe_tests" /
                (std::string(info->test_suite_name()) + "." + info->name());
            fs::remove_all(dir);
            fs::create_directories(dir);
            writeFile(pathA(), fixtureA());
            writeFile(pathB(), fixtureB());
        }

        void TearDown() override
        {
            std::error_code ec;
            fs::remove_all(dir, ec);
        }

        fs::path pathA() const { return dir / "A.prefs"; }
        fs::path pathB() const { return dir / "B.prefs"; }

        static void writeFile(fs::path const& p, std::string const& content)
        {
            std::ofstream out(p, std::ios::binary | std::ios::trunc);
            out.write(content.data(), static_cast<std::streamsize>(content.size()));
        }

        static std::string readFile(fs::path const& p)
        {
            std::ifstream in(p, std::ios::binary);
            std::ostringstream ss;
            ss << in.rdbuf();
            return ss.str();
        }

        spe::Config config() const
        {
            spe::Config c;
            c.prefs_path_a = pathA().string();
            c.prefs_path_b = pathB().string();
            return c;
        }

        CommitResult commit(std::vector<Operation> const& ops) { return spe::commit_operations(config(), ops); }

        static std::map<std::string, std::string> keybinds(fs::path const& p)
        {
            return spe::load_prefs(p).keybinds;
        }

        static std::map<std::string, Tmpl> grids(fs::path const& p)
        {
            std::map<std::string, Tmpl> m;
            for (auto const& t : spe::load_prefs(p).grid_templates)
                m[t.name] = Tmpl{t.icon, t.parts};
            return m;
        }

        static std::map<std::string, Tmpl> factories(fs::path const& p)
        {
            std::map<std::string, Tmpl> m;
            for (auto const& t : spe::load_prefs(p).factory_templates)
                m[t.name] = Tmpl{t.icon, t.parts};
            return m;
        }

        static Operation op(Section s, std::string key, OpType t, Side src, bool both = false)
        {
            return Operation{s, std::move(key), t, src, both};
        }
    };

    // ===== Backup behavior ==============================================

    TEST_F(CommitTest, BacksUpOnlyTheModifiedFile)
    {
        const std::string aBefore = readFile(pathA());
        const auto r = commit({op(Section::Keybinds, "KeyAOnly", OpType::Copy, Side::A)}); // modifies B

        ASSERT_TRUE(r.ok) << r.error;
        ASSERT_EQ(r.filesWritten.size(), 1u);
        EXPECT_EQ(r.filesWritten[0], pathB().string());
        ASSERT_EQ(r.backupsCreated.size(), 1u);
        EXPECT_EQ(r.backupsCreated[0], pathB().string() + ".bak.1");

        // A is neither backed up nor changed.
        EXPECT_FALSE(fs::exists(pathA().string() + ".bak.1"));
        EXPECT_EQ(readFile(pathA()), aBefore);
    }

    TEST_F(CommitTest, CountedBackupsIncrement)
    {
        const auto ops = std::vector<Operation>{op(Section::Keybinds, "KeyAOnly", OpType::Copy, Side::A)};
        commit(ops);
        commit(ops);
        commit(ops);

        EXPECT_TRUE(fs::exists(pathB().string() + ".bak.1"));
        EXPECT_TRUE(fs::exists(pathB().string() + ".bak.2"));
        EXPECT_TRUE(fs::exists(pathB().string() + ".bak.3"));
        EXPECT_FALSE(fs::exists(pathB().string() + ".bak.4"));
    }

    TEST_F(CommitTest, BackupHoldsPreCommitContent)
    {
        const std::string b0 = readFile(pathB());
        const auto ops = std::vector<Operation>{op(Section::Keybinds, "KeyAOnly", OpType::Copy, Side::A)};

        commit(ops);
        EXPECT_EQ(readFile(pathB().string() + ".bak.1"), b0); // .bak.1 == original bytes
        const std::string b1 = readFile(pathB());

        commit(ops);
        EXPECT_EQ(readFile(pathB().string() + ".bak.2"), b1); // .bak.2 == state before 2nd commit
    }

    TEST_F(CommitTest, NoOpsWritesNothing)
    {
        const std::string a0 = readFile(pathA());
        const std::string b0 = readFile(pathB());
        const auto r = commit({});

        EXPECT_TRUE(r.ok);
        EXPECT_TRUE(r.filesWritten.empty());
        EXPECT_TRUE(r.backupsCreated.empty());
        EXPECT_EQ(readFile(pathA()), a0);
        EXPECT_EQ(readFile(pathB()), b0);
    }

    // ===== Only the requested change is applied ==========================

    TEST_F(CommitTest, CopyKeybindAddsOnlyThatEntry)
    {
        auto before = keybinds(pathB());
        commit({op(Section::Keybinds, "KeyAOnly", OpType::Copy, Side::A)});
        auto after = keybinds(pathB());

        auto expected = before;
        expected["KeyAOnly"] = "act_a_only";
        EXPECT_EQ(after, expected); // exactly one key added, everything else identical
    }

    TEST_F(CommitTest, CopyKeybindOverwritesChangedValueOnly)
    {
        auto before = keybinds(pathB());
        commit({op(Section::Keybinds, "KeyDiff", OpType::Copy, Side::A)});
        auto after = keybinds(pathB());

        auto expected = before;
        expected["KeyDiff"] = "act_a"; // A's value wins
        EXPECT_EQ(after, expected);
    }

    TEST_F(CommitTest, CopyKeybindReverseModifiesAOnly)
    {
        const std::string bBefore = readFile(pathB());
        const auto r = commit({op(Section::Keybinds, "KeyBOnly", OpType::Copy, Side::B)}); // B -> A

        ASSERT_TRUE(r.ok) << r.error;
        ASSERT_EQ(r.filesWritten.size(), 1u);
        EXPECT_EQ(r.filesWritten[0], pathA().string());
        EXPECT_EQ(readFile(pathB()), bBefore); // B untouched
        EXPECT_EQ(keybinds(pathA()).at("KeyBOnly"), "act_b_only");
    }

    TEST_F(CommitTest, RemoveKeybindFromB)
    {
        auto before = keybinds(pathB());
        commit({op(Section::Keybinds, "KeyBOnly", OpType::Remove, Side::B)});
        auto after = keybinds(pathB());

        auto expected = before;
        expected.erase("KeyBOnly");
        EXPECT_EQ(after, expected);
    }

    TEST_F(CommitTest, RemoveKeybindFromA)
    {
        auto before = keybinds(pathA());
        commit({op(Section::Keybinds, "KeyAOnly", OpType::Remove, Side::A)});
        auto after = keybinds(pathA());

        auto expected = before;
        expected.erase("KeyAOnly");
        EXPECT_EQ(after, expected);
    }

    TEST_F(CommitTest, RemoveBothSidesRemovesEverywhereAndBacksUpBoth)
    {
        const auto r = commit({op(Section::Keybinds, "KeyShared", OpType::Remove, Side::A, /*both*/ true)});

        ASSERT_TRUE(r.ok) << r.error;
        EXPECT_EQ(r.filesWritten.size(), 2u);   // both files changed
        EXPECT_EQ(r.backupsCreated.size(), 2u); // both backed up
        EXPECT_EQ(keybinds(pathA()).count("KeyShared"), 0u);
        EXPECT_EQ(keybinds(pathB()).count("KeyShared"), 0u);
    }

    TEST_F(CommitTest, UnrelatedGlobalsAndOtherSectionsPreserved)
    {
        commit({op(Section::Keybinds, "KeyAOnly", OpType::Copy, Side::A)});

        // Other keybinds unchanged.
        auto kb = keybinds(pathB());
        EXPECT_EQ(kb.at("KeyBOnly"), "act_b_only");
        EXPECT_EQ(kb.at("KeyShared"), "act_shared");
        // Grid templates on B unchanged.
        auto g = grids(pathB());
        EXPECT_EQ(g.count("GridOnlyB"), 1u);
        EXPECT_EQ(g.count("GridOnlyA"), 0u);
        // The unrelated Options global survives re-serialization.
        const std::string serialized = spe::load_and_serialize(pathB());
        EXPECT_NE(serialized.find("nickname = \"other\""), std::string::npos);
        EXPECT_NE(serialized.find("Options"), std::string::npos);
    }

    // ===== Templates: grid + factory ====================================

    TEST_F(CommitTest, CopyGridTemplateCarriesFullData)
    {
        auto srcTmpl = grids(pathA()).at("GridOnlyA");
        commit({op(Section::GridTemplates, "GridOnlyA", OpType::Copy, Side::A)});

        auto g = grids(pathB());
        ASSERT_EQ(g.count("GridOnlyA"), 1u);
        EXPECT_EQ(g.at("GridOnlyA"), srcTmpl);  // full parts + icon copied, not a rendered string
        EXPECT_EQ(g.count("GridOnlyB"), 1u);    // existing template untouched
    }

    TEST_F(CommitTest, CopyFactoryTemplateCreatesArrayOnTarget)
    {
        EXPECT_TRUE(factories(pathB()).empty()); // B has no factory templates initially
        auto srcTmpl = factories(pathA()).at("FacOnlyA");

        const auto r = commit({op(Section::FactoryTemplates, "FacOnlyA", OpType::Copy, Side::A)});
        ASSERT_TRUE(r.ok) << r.error;

        auto f = factories(pathB());
        ASSERT_EQ(f.count("FacOnlyA"), 1u);
        EXPECT_EQ(f.at("FacOnlyA"), srcTmpl);
    }

    TEST_F(CommitTest, RemoveGridTemplate)
    {
        commit({op(Section::GridTemplates, "GridOnlyB", OpType::Remove, Side::B)});
        EXPECT_EQ(grids(pathB()).count("GridOnlyB"), 0u);
    }

    // ===== Combinatorics ================================================

    TEST_F(CommitTest, BatchOfOpsOnOneSideMakesOneBackup)
    {
        const auto r = commit({
            op(Section::Keybinds, "KeyAOnly", OpType::Copy, Side::A),
            op(Section::Keybinds, "KeyDiff", OpType::Copy, Side::A),
            op(Section::GridTemplates, "GridOnlyA", OpType::Copy, Side::A),
        });

        ASSERT_TRUE(r.ok) << r.error;
        EXPECT_EQ(r.filesWritten.size(), 1u);   // only B
        EXPECT_EQ(r.backupsCreated.size(), 1u); // one backup despite 3 ops

        auto kb = keybinds(pathB());
        EXPECT_EQ(kb.at("KeyAOnly"), "act_a_only");
        EXPECT_EQ(kb.at("KeyDiff"), "act_a");
        EXPECT_EQ(grids(pathB()).count("GridOnlyA"), 1u);
    }

    TEST_F(CommitTest, OpsTouchingBothSidesBackUpBoth)
    {
        const auto r = commit({
            op(Section::Keybinds, "KeyAOnly", OpType::Copy, Side::A),  // -> B
            op(Section::Keybinds, "KeyBOnly", OpType::Copy, Side::B),  // -> A
        });

        ASSERT_TRUE(r.ok) << r.error;
        EXPECT_EQ(r.filesWritten.size(), 2u);
        EXPECT_EQ(r.backupsCreated.size(), 2u);
        EXPECT_TRUE(fs::exists(pathA().string() + ".bak.1"));
        EXPECT_TRUE(fs::exists(pathB().string() + ".bak.1"));
        EXPECT_EQ(keybinds(pathA()).at("KeyBOnly"), "act_b_only");
        EXPECT_EQ(keybinds(pathB()).at("KeyAOnly"), "act_a_only");
    }

    TEST_F(CommitTest, CommittedFileStillRoundTrips)
    {
        commit({op(Section::Keybinds, "KeyAOnly", OpType::Copy, Side::A),
                op(Section::GridTemplates, "GridOnlyA", OpType::Copy, Side::A)});

        // Re-serializing the committed file must be stable (valid Lua, no drift).
        const std::string once = spe::load_and_serialize(pathB());
        const fs::path tmp = dir / "B_round.prefs";
        writeFile(tmp, once);
        EXPECT_EQ(spe::load_and_serialize(tmp), once);
    }

    // ===== Reorder tab: template ordering ===============================

    // A fixture with several templates so order is meaningful.
    const char* reorderFixture()
    {
        return R"(profile = {
    current = 1,
    profiles = {
        {
            build_templates = {
                { templateData = { 1, 1, { "u1", 1, 0, 0 } }, name = "G1", icon = "u1" },
                { templateData = { 1, 1, { "u2", 2, 0, 0 } }, name = "G2", icon = "u2" },
                { templateData = { 1, 1, { "u3", 3, 0, 0 } }, name = "G3", icon = "u3" },
            },
            build_templates_factory = {
                { templateData = { { id = "f1", count = 1 } }, name = "F1", icon = "f1" },
                { templateData = { { id = "f2", count = 2 } }, name = "F2", icon = "f2" },
            },
        },
    },
}
)";
    }

    std::vector<std::string> namesOf(spe::dto::TemplateSet const& s, Section section)
    {
        for (auto const& o : s.sections)
            if (o.section == section)
                return o.names;
        return {};
    }

    spe::dto::ReorderRequest reorderReq(Side side, std::vector<std::string> grid, std::vector<std::string> factory)
    {
        return spe::dto::ReorderRequest{
            side, {{Section::GridTemplates, std::move(grid)}, {Section::FactoryTemplates, std::move(factory)}}};
    }

    TEST_F(CommitTest, LoadTemplateSetReturnsFileOrder)
    {
        writeFile(pathA(), reorderFixture());
        const auto set = spe::load_template_set(pathA());

        ASSERT_TRUE(set.ok) << set.error;
        EXPECT_EQ(namesOf(set, Section::GridTemplates), (std::vector<std::string>{"G1", "G2", "G3"}));
        EXPECT_EQ(namesOf(set, Section::FactoryTemplates), (std::vector<std::string>{"F1", "F2"}));
    }

    TEST_F(CommitTest, ReorderGridRewritesOrderAndBacksUp)
    {
        writeFile(pathA(), reorderFixture());
        const auto r = spe::reorder_templates(config(), reorderReq(Side::A, {"G3", "G1", "G2"}, {"F1", "F2"}));

        ASSERT_TRUE(r.ok) << r.error;
        ASSERT_EQ(r.filesWritten.size(), 1u);
        EXPECT_EQ(r.filesWritten[0], pathA().string());
        EXPECT_TRUE(fs::exists(pathA().string() + ".bak.1"));

        const auto set = spe::load_template_set(pathA());
        EXPECT_EQ(namesOf(set, Section::GridTemplates), (std::vector<std::string>{"G3", "G1", "G2"}));
        EXPECT_EQ(namesOf(set, Section::FactoryTemplates), (std::vector<std::string>{"F1", "F2"})); // unchanged
    }

    TEST_F(CommitTest, ReorderFactorySection)
    {
        writeFile(pathA(), reorderFixture());
        spe::reorder_templates(config(), reorderReq(Side::A, {"G1", "G2", "G3"}, {"F2", "F1"}));
        const auto set = spe::load_template_set(pathA());
        EXPECT_EQ(namesOf(set, Section::FactoryTemplates), (std::vector<std::string>{"F2", "F1"}));
    }

    TEST_F(CommitTest, ReorderNoChangeWritesNothing)
    {
        writeFile(pathA(), reorderFixture());
        const auto r = spe::reorder_templates(config(), reorderReq(Side::A, {"G1", "G2", "G3"}, {"F1", "F2"}));

        ASSERT_TRUE(r.ok) << r.error;
        EXPECT_TRUE(r.filesWritten.empty());        // identical order -> no write
        EXPECT_FALSE(fs::exists(pathA().string() + ".bak.1"));
    }

    TEST_F(CommitTest, ReorderPartialListAppendsRemainder)
    {
        writeFile(pathA(), reorderFixture());
        // Only name G2 listed; G1 and G3 keep their relative order at the end.
        spe::reorder_templates(config(), reorderReq(Side::A, {"G2"}, {"F1", "F2"}));
        const auto set = spe::load_template_set(pathA());
        EXPECT_EQ(namesOf(set, Section::GridTemplates), (std::vector<std::string>{"G2", "G1", "G3"}));
    }

    TEST_F(CommitTest, ReorderPreservesTemplateData)
    {
        writeFile(pathA(), reorderFixture());
        auto before = grids(pathA()).at("G2");
        spe::reorder_templates(config(), reorderReq(Side::A, {"G3", "G2", "G1"}, {"F1", "F2"}));
        auto after = grids(pathA()).at("G2");
        EXPECT_EQ(after, before); // only order changed, contents intact
    }

    // ===== Team colors ==================================================
    // B deliberately has no teamColorSettings at all, mirroring a fresh client.

    TEST_F(CommitTest, ColorCopyCreatesTheWholeSettingsTreeInTarget)
    {
        ASSERT_TRUE(spe::load_prefs(pathB()).colors.empty());

        const auto r = commit({
            op(Section::Colors, "Allies[1]", OpType::Copy, Side::A),
            op(Section::Colors, "Allies[2]", OpType::Copy, Side::A),
            op(Section::Colors, "Player[1]", OpType::Copy, Side::A),
            op(Section::Colors, "autoEnable", OpType::Copy, Side::A),
        });
        ASSERT_TRUE(r.ok) << r.error;

        const auto colors = spe::load_prefs(pathB()).colors;
        EXPECT_EQ(colors.at("Allies[1]"), "ffaaaaaa");
        EXPECT_EQ(colors.at("Allies[2]"), "ffbbbbbb");
        EXPECT_EQ(colors.at("Player[1]"), "ff112233");
        EXPECT_EQ(colors.at("autoEnable"), "true");

        // Source untouched.
        EXPECT_EQ(spe::load_prefs(pathA()).colors.at("Allies[1]"), "ffaaaaaa");
    }

    TEST_F(CommitTest, ColorCopyOfASingleHighSlotStaysContiguous)
    {
        // Copying only Allies[2] into a file with no colours at all would leave
        // a hole at index 1; Lua's array part would then stop before it.
        const auto r = commit({op(Section::Colors, "Allies[2]", OpType::Copy, Side::A)});
        ASSERT_TRUE(r.ok) << r.error;

        const auto colors = spe::load_prefs(pathB()).colors;
        EXPECT_EQ(colors.at("Allies[1]"), "ffbbbbbb"); // squeezed down to slot 1
        EXPECT_FALSE(colors.contains("Allies[2]"));
    }

    TEST_F(CommitTest, ColorRemoveCompactsTheArray)
    {
        const auto r = commit({op(Section::Colors, "Allies[1]", OpType::Remove, Side::A)});
        ASSERT_TRUE(r.ok) << r.error;

        const auto colors = spe::load_prefs(pathA()).colors;
        EXPECT_EQ(colors.at("Allies[1]"), "ffbbbbbb"); // the survivor moved up
        EXPECT_FALSE(colors.contains("Allies[2]"));
        EXPECT_EQ(colors.at("Player[1]"), "ff112233"); // other groups untouched
    }

    TEST_F(CommitTest, ColorCopyLeavesEverythingElseAlone)
    {
        const auto keysBefore = keybinds(pathB());
        const auto gridsBefore = grids(pathB());
        const auto modsBefore = spe::load_prefs(pathB()).active_mods;

        ASSERT_TRUE(commit({op(Section::Colors, "Player[1]", OpType::Copy, Side::A)}).ok);

        EXPECT_EQ(keybinds(pathB()), keysBefore);
        EXPECT_EQ(grids(pathB()), gridsBefore);
        EXPECT_EQ(spe::load_prefs(pathB()).active_mods, modsBefore);
    }

    // ===== Game options ==================================================

    TEST_F(CommitTest, OptionCopyChangesOnlyThatOption)
    {
        const auto r = commit({op(Section::GameOptions, "vsync", OpType::Copy, Side::B)}); // B -> A
        ASSERT_TRUE(r.ok) << r.error;

        const auto options = spe::load_prefs(pathA()).options;
        EXPECT_EQ(options.at("vsync"), "1");            // taken from B
        EXPECT_EQ(options.at("master_volume"), "16");   // A's own value kept
        EXPECT_EQ(options.at("only_in_a"), "1");        // A-only option survives
    }

    TEST_F(CommitTest, OptionCopyAddsAnOptionMissingInTarget)
    {
        ASSERT_FALSE(spe::load_prefs(pathB()).options.contains("only_in_a"));

        ASSERT_TRUE(commit({op(Section::GameOptions, "only_in_a", OpType::Copy, Side::A)}).ok);
        EXPECT_EQ(spe::load_prefs(pathB()).options.at("only_in_a"), "1");
    }

    // ===== Key actions ===================================================

    TEST_F(CommitTest, KeyActionCopyCarriesTheWholeDefinition)
    {
        ASSERT_TRUE(spe::load_prefs(pathB()).key_actions.empty());

        ASSERT_TRUE(commit({op(Section::KeyActions, "ActAOnly", OpType::Copy, Side::A)}).ok);

        // The rendered form is "category | action": both fields made the trip.
        EXPECT_EQ(spe::load_prefs(pathB()).key_actions.at("ActAOnly"), "Mod X | UI_Lua doThing");
    }

    // ===== Active mods ===================================================

    TEST_F(CommitTest, ModCopyEnablesItInTheTarget)
    {
        ASSERT_FALSE(spe::load_prefs(pathB()).active_mods.contains("mod-a"));

        ASSERT_TRUE(commit({op(Section::Mods, "mod-a", OpType::Copy, Side::A)}).ok);

        const auto mods = spe::load_prefs(pathB()).active_mods;
        EXPECT_EQ(mods.at("mod-a"), "true");
        EXPECT_EQ(mods.at("mod-b"), "true");      // B's own mod still enabled
        EXPECT_EQ(mods.at("mod-shared"), "true"); // untouched
    }

    TEST_F(CommitTest, ModRemoveDisablesItOnOneSideOnly)
    {
        ASSERT_TRUE(commit({op(Section::Mods, "mod-shared", OpType::Remove, Side::A)}).ok);

        EXPECT_FALSE(spe::load_prefs(pathA()).active_mods.contains("mod-shared"));
        EXPECT_TRUE(spe::load_prefs(pathB()).active_mods.contains("mod-shared"));
    }

    TEST_F(CommitTest, ApplyModsWritesExactlyTheRequestedSet)
    {
        ModApplyRequest req;
        req.side = Side::B;
        req.enabled = {"mod-b", "mod-new"}; // mod-shared dropped, mod-new added

        const auto r = spe::apply_mods(config(), req);
        ASSERT_TRUE(r.ok) << r.error;
        ASSERT_EQ(r.filesWritten.size(), 1u);
        EXPECT_EQ(r.backupsCreated[0], pathB().string() + ".bak.1");

        const auto mods = spe::load_prefs(pathB()).active_mods;
        EXPECT_EQ(mods.size(), 2u);
        EXPECT_TRUE(mods.contains("mod-b"));
        EXPECT_TRUE(mods.contains("mod-new"));
        EXPECT_FALSE(mods.contains("mod-shared"));
    }

    TEST_F(CommitTest, ApplyModsRefusesToWipeEveryModByOmission)
    {
        // An empty list without allowEmpty means "the list never loaded".
        ModApplyRequest req;
        req.side = Side::B;
        req.enabled = {};
        req.allowEmpty = false;

        const std::string before = readFile(pathB());
        const auto r = spe::apply_mods(config(), req);

        EXPECT_FALSE(r.ok);
        EXPECT_TRUE(r.filesWritten.empty());
        EXPECT_EQ(readFile(pathB()), before);                    // untouched
        EXPECT_EQ(spe::load_prefs(pathB()).active_mods.size(), 2u); // mods still there
    }

    TEST_F(CommitTest, ApplyModsCanStillDisableEverythingDeliberately)
    {
        ModApplyRequest req;
        req.side = Side::B;
        req.enabled = {};
        req.allowEmpty = true; // the user really did untick them all

        const auto r = spe::apply_mods(config(), req);
        ASSERT_TRUE(r.ok) << r.error;
        EXPECT_TRUE(spe::load_prefs(pathB()).active_mods.empty());
    }

    TEST_F(CommitTest, ApplyModsWithNoChangeWritesNothing)
    {
        ModApplyRequest req;
        req.side = Side::B;
        req.enabled = {"mod-shared", "mod-b"}; // exactly what B already has

        const std::string before = readFile(pathB());
        const auto r = spe::apply_mods(config(), req);

        ASSERT_TRUE(r.ok) << r.error;
        EXPECT_TRUE(r.filesWritten.empty());
        EXPECT_TRUE(r.backupsCreated.empty());
        EXPECT_FALSE(fs::exists(pathB().string() + ".bak.1"));
        EXPECT_EQ(readFile(pathB()), before);
    }

    TEST_F(CommitTest, ApplyModsLeavesTheRestOfTheFileIntact)
    {
        const auto keysBefore = keybinds(pathB());
        const auto gridsBefore = grids(pathB());
        const auto optionsBefore = spe::load_prefs(pathB()).options;

        ModApplyRequest req;
        req.side = Side::B;
        req.enabled = {"mod-b"};
        ASSERT_TRUE(spe::apply_mods(config(), req).ok);

        EXPECT_EQ(keybinds(pathB()), keysBefore);
        EXPECT_EQ(grids(pathB()), gridsBefore);
        EXPECT_EQ(spe::load_prefs(pathB()).options, optionsBefore);
    }

    // ===== The mod catalogue =============================================

    TEST_F(CommitTest, ModSetResolvesNamesAndFlagsUninstalledMods)
    {
        // A mods directory with metadata for mod-b only.
        const auto modsDir = dir / "mods";
        fs::create_directories(modsDir / "SomeMod");
        writeFile(modsDir / "SomeMod" / "mod_info.lua",
                  "name = \"Some Mod\"\nuid = \"mod-b\"\nversion = 4\nauthor = \"someone\"\nui_only = true\n");

        auto cfg = config();
        cfg.mods_dir = modsDir.string();

        const auto set = spe::load_mod_set(cfg, Side::B);
        ASSERT_TRUE(set.ok) << set.error;

        std::map<std::string, ModInfo> byUid;
        for (auto const& m : set.mods)
            byUid[m.uid] = m;

        // mod-b: installed, named, and enabled in B.
        ASSERT_TRUE(byUid.contains("mod-b"));
        EXPECT_EQ(byUid.at("mod-b").name, "Some Mod");
        EXPECT_EQ(byUid.at("mod-b").author, "someone");
        EXPECT_EQ(byUid.at("mod-b").version, 4);
        EXPECT_TRUE(byUid.at("mod-b").uiOnly);
        EXPECT_TRUE(byUid.at("mod-b").installed);
        EXPECT_TRUE(byUid.at("mod-b").enabled);

        // mod-shared: active in the file but has no mod_info.lua anywhere.
        ASSERT_TRUE(byUid.contains("mod-shared"));
        EXPECT_FALSE(byUid.at("mod-shared").installed);
        EXPECT_TRUE(byUid.at("mod-shared").enabled);

        // mod-a belongs to file A only, so it must not appear for side B.
        EXPECT_FALSE(byUid.contains("mod-a"));
    }

    TEST_F(CommitTest, ModSetSurvivesAMissingModsDirectory)
    {
        auto cfg = config();
        cfg.mods_dir = (dir / "does-not-exist").string();

        const auto set = spe::load_mod_set(cfg, Side::B);
        ASSERT_TRUE(set.ok) << set.error;
        // Still lists what the prefs file has enabled, just without metadata.
        EXPECT_EQ(set.mods.size(), 2u);
        for (auto const& m : set.mods)
            EXPECT_FALSE(m.installed);
    }

    // ===== The diff surfaces the new sections ============================

    TEST_F(CommitTest, DiffReportsColorsOptionsAndMods)
    {
        const auto a = spe::load_prefs(pathA());
        const auto b = spe::load_prefs(pathB());
        const auto diff = spe::build_diff(a, b, pathA().string(), pathB().string(), {{"mod-a", "Mod Ay"}});

        std::map<Section, std::vector<DiffEntry>> bySection;
        for (auto const& s : diff.sections)
            bySection[s.section] = s.entries;

        const auto find = [&](Section s, std::string const& key) -> const DiffEntry* {
            for (auto const& e : bySection[s])
                if (e.key == key)
                    return &e;
            return nullptr;
        };

        // Colors exist only in A.
        const auto* color = find(Section::Colors, "Allies[1]");
        ASSERT_NE(color, nullptr);
        EXPECT_EQ(color->kind, DiffKind::OnlyInA);
        EXPECT_EQ(color->valueA, "ffaaaaaa");

        // vsync differs; master_volume differs; equal values are not reported.
        const auto* vsync = find(Section::GameOptions, "vsync");
        ASSERT_NE(vsync, nullptr);
        EXPECT_EQ(vsync->kind, DiffKind::Changed);
        EXPECT_EQ(vsync->valueA, "0");
        EXPECT_EQ(vsync->valueB, "1");

        // mod-shared is on in both, so it is NOT a difference.
        EXPECT_EQ(find(Section::Mods, "mod-shared"), nullptr);

        // mod-a is A-only and carries its friendly name as the label.
        const auto* modA = find(Section::Mods, "mod-a");
        ASSERT_NE(modA, nullptr);
        EXPECT_EQ(modA->kind, DiffKind::OnlyInA);
        EXPECT_EQ(modA->label, "Mod Ay");

        // The A-only key action shows up too.
        const auto* action = find(Section::KeyActions, "ActAOnly");
        ASSERT_NE(action, nullptr);
        EXPECT_EQ(action->kind, DiffKind::OnlyInA);
    }
}
