#include "config.hpp"
#include "diff.hpp"
#include "prefs.hpp"
#include "prefs_writer.hpp"

#include <algorithm>
#include <exception>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace
{
    // Load a prefs file, re-serialize it, reload the serialized output, and diff
    // the two. A correct serializer round-trips to an empty diff. Returns 0 on
    // success. This gates the Lua serializer's correctness.
    int selftestRoundtrip(const std::filesystem::path& path)
    {
        const std::filesystem::path tmp = std::filesystem::temp_directory_path() / "spe_roundtrip.prefs";

        const std::string serialized = spe::load_and_serialize(path);
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            out.write(serialized.data(), static_cast<std::streamsize>(serialized.size()));
        }

        const spe::Prefs original = spe::load_prefs(path);
        const spe::Prefs reparsed = spe::load_prefs(tmp);
        const auto diff = spe::build_diff(original, reparsed, path.string(), tmp.string());

        std::size_t differences = 0;
        for (auto const& section : diff.sections)
            differences += section.entries.size();

        if (differences == 0)
        {
            std::cout << "roundtrip PASS: " << path.string() << " (serialized " << serialized.size() << " bytes)\n";
            return 0;
        }

        std::cout << "roundtrip FAIL: " << differences << " difference(s) after re-serialization\n";
        spe::diff_prefs(original, reparsed, "orig", "reparsed", std::cout);
        return 1;
    }

    // Exercises the full commit path on TEMP COPIES of the two configured files:
    // copy a keybind A->B, remove a B-only keybind, copy an A-only grid template
    // to B; then verify the results and that a counted backup was made.
    int selftestCommit()
    {
        namespace fs = std::filesystem;
        const auto cfg = spe::load_config();
        const auto srcA = spe::expand_tilde(cfg.prefs_path_a);
        const auto srcB = spe::expand_tilde(cfg.prefs_path_b);

        const auto dir = fs::temp_directory_path() / "spe_commit_test";
        fs::remove_all(dir);
        fs::create_directories(dir);
        const auto tmpA = dir / "A.prefs";
        const auto tmpB = dir / "B.prefs";
        fs::copy_file(srcA, tmpA);
        fs::copy_file(srcB, tmpB);

        spe::Config c;
        c.prefs_path_a = tmpA.string();
        c.prefs_path_b = tmpB.string();

        const spe::Prefs a0 = spe::load_prefs(tmpA);
        const spe::Prefs b0 = spe::load_prefs(tmpB);
        const auto diff = spe::build_diff(a0, b0, "A", "B");

        std::string copyKey, removeKey, tmplKey;
        for (auto const& e : diff.sections[0].entries) // Keybinds
        {
            if (e.kind == spe::dto::DiffKind::OnlyInA && copyKey.empty())
                copyKey = e.key;
            if (e.kind == spe::dto::DiffKind::OnlyInB && removeKey.empty())
                removeKey = e.key;
        }
        for (auto const& e : diff.sections[1].entries) // Grid templates
            if (e.kind == spe::dto::DiffKind::OnlyInA && tmplKey.empty())
                tmplKey = e.key;

        std::cout << "test ops: copyKey='" << copyKey << "' removeKey='" << removeKey << "' tmpl='" << tmplKey
                  << "'\n";

        std::vector<spe::dto::Operation> ops;
        if (!copyKey.empty())
            ops.push_back({spe::dto::Section::Keybinds, copyKey, spe::dto::OpType::Copy, spe::dto::Side::A, false});
        if (!removeKey.empty())
            ops.push_back({spe::dto::Section::Keybinds, removeKey, spe::dto::OpType::Remove, spe::dto::Side::B, false});
        if (!tmplKey.empty())
            ops.push_back({spe::dto::Section::GridTemplates, tmplKey, spe::dto::OpType::Copy, spe::dto::Side::A, false});

        const auto result = spe::commit_operations(c, ops);

        int failures = 0;
        auto check = [&](bool cond, std::string const& what) {
            std::cout << (cond ? "  PASS " : "  FAIL ") << what << "\n";
            if (!cond)
                ++failures;
        };

        check(result.ok, std::string{"commit ok"} + (result.ok ? "" : (": " + result.error)));
        check(result.filesWritten.size() == 1 && result.filesWritten[0] == tmpB.string(), "only B written");
        check(result.backupsCreated.size() == 1 && fs::exists(tmpB.string() + ".bak.1"), "B backup .bak.1 created");

        const spe::Prefs b1 = spe::load_prefs(tmpB);
        if (!copyKey.empty())
            check(b1.keybinds.count(copyKey) && b1.keybinds.at(copyKey) == a0.keybinds.at(copyKey),
                  "keybind copied A->B");
        if (!removeKey.empty())
            check(b1.keybinds.count(removeKey) == 0, "keybind removed from B");
        if (!tmplKey.empty())
        {
            const auto& av = a0.grid_templates;
            auto srcIt = std::find_if(av.begin(), av.end(), [&](auto const& t) { return t.name == tmplKey; });
            auto dstIt = std::find_if(b1.grid_templates.begin(), b1.grid_templates.end(),
                                      [&](auto const& t) { return t.name == tmplKey; });
            check(dstIt != b1.grid_templates.end() && srcIt != av.end() && dstIt->parts == srcIt->parts &&
                      dstIt->icon == srcIt->icon,
                  "grid template copied A->B (full data)");
        }

        // A second commit should produce .bak.2 (counted backups).
        const auto result2 = spe::commit_operations(c, ops);
        check(result2.ok && fs::exists(tmpB.string() + ".bak.2"), "second commit makes .bak.2");

        std::cout << (failures == 0 ? "commit selftest PASS\n" : "commit selftest FAIL\n");
        return failures == 0 ? 0 : 1;
    }

    int printDiff()
    {
        const spe::Config config = spe::load_config();
        const auto pathA = spe::expand_tilde(config.prefs_path_a);
        const auto pathB = spe::expand_tilde(config.prefs_path_b);

        std::cout << "config: " << spe::config_file_path().string() << "\n";
        std::cout << "A: " << pathA.string() << "\n";
        std::cout << "B: " << pathB.string() << "\n\n";

        const spe::Prefs a = spe::load_prefs(pathA);
        const spe::Prefs b = spe::load_prefs(pathB);
        spe::diff_prefs(a, b, "A", "B", std::cout);
        return 0;
    }
}

int main(int argc, char** argv)
{
    try
    {
        if (argc >= 2 && std::string{argv[1]} == "--selftest-roundtrip")
        {
            std::filesystem::path path = argc >= 3 ? std::filesystem::path{argv[2]}
                                                   : spe::expand_tilde(spe::load_config().prefs_path_a);
            return selftestRoundtrip(path);
        }
        if (argc >= 2 && std::string{argv[1]} == "--selftest-commit")
            return selftestCommit();
        return printDiff();
    }
    catch (const std::exception& ex)
    {
        std::cerr << "error: " << ex.what() << "\n";
        return 1;
    }
}
