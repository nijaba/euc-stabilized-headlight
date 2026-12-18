// U-PLAN-01: the test plan and the tests agree.
//
// - Every void function in a .cpp file under firmware/test whose name starts with
//   test_ follows the pattern test_U_<AREA>_<NN>_<name>: the U- ID written with
//   underscores (test_U_FILT_02_x for U-FILT-02), AREA in capital letters only, NN in
//   digits, and <name> not empty. One that doesn't can't back a plan row, so it is
//   reported. Headers and functions returning anything else are not scanned.
// - Every test function's ID has a row in docs/test-plan.md.
// - Every test function has a direct RUN_TEST() call for it in its file, outside
//   comments and string and character literals. A test with none counts as missing.
//   This is a text scan: it does not see the preprocessor, so a RUN_TEST inside
//   #if 0, or in code that never runs, still counts, and a RUN_TEST inside a wrapper
//   macro is not seen (the failure message says so).
// - Every U- row whose status is not "–" (not automated yet) has at least one test
//   with a RUN_TEST call.
//
// U-PLAN-02 checks the scanner itself on small source fixtures; U-PLAN-03 checks the
// naming rule and the failure messages.
#include <unity.h>

#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <string>

namespace fs = std::filesystem;

namespace {

fs::path project_dir() { return fs::path(HL_PROJECT_DIR); }   // firmware/, set in platformio.ini

std::string read_file(const fs::path& p) {
    std::ifstream in(p);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

std::string trim(const std::string& s) {
    const auto a = s.find_first_not_of(" \t\r");
    if (a == std::string::npos) return "";
    const auto b = s.find_last_not_of(" \t\r");
    return s.substr(a, b - a + 1);
}

bool raw_prefix(const std::string& w) {
    return w == "R" || w == "uR" || w == "UR" || w == "LR" || w == "u8R";
}

bool char_prefix(const std::string& w) { return w == "u" || w == "U" || w == "L" || w == "u8"; }

bool ident_char(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

// The identifier (or number) that ends just before position i, e.g. "u8" in u8'a'.
std::string word_before(const std::string& src, size_t i) {
    size_t j = i;
    while (j > 0 && ident_char(src[j - 1])) --j;
    return src.substr(j, i - j);
}

// True when the newline at position i ends a line that finishes with a backslash, so
// the next line continues it.
bool continued(const std::string& src, size_t i) {
    if (i > 0 && src[i - 1] == '\\') return true;
    return i > 1 && src[i - 1] == '\r' && src[i - 2] == '\\';
}

// C++ source with comments, string literals and character literals blanked out
// (each replaced by a space), so that only code is scanned. Most newlines are kept,
// but not all (a backslash-newline inside a literal is dropped), so positions in the
// result don't map back to source lines.
std::string code_only(const std::string& src) {
    std::string out;
    out.reserve(src.size());
    const size_t n = src.size();
    size_t i = 0;
    while (i < n) {
        const char c = src[i];
        if (c == '/' && i + 1 < n && src[i + 1] == '/') {
            // A line comment ends at a newline, unless a backslash continues the line.
            for (; i < n && !(src[i] == '\n' && !continued(src, i)); ++i)
                if (src[i] == '\n') out += '\n';
            out += ' ';
        } else if (c == '/' && i + 1 < n && src[i + 1] == '*') {
            const auto end = src.find("*/", i + 2);
            const size_t stop = end == std::string::npos ? n : end + 2;
            for (; i < stop; ++i) if (src[i] == '\n') out += '\n';
            out += ' ';
        } else if (c == '"' && raw_prefix(word_before(src, i))) {
            // Raw string R"delim( ... )delim"
            const auto open = src.find('(', i + 1);
            if (open == std::string::npos) { i = n; break; }
            const std::string close = ")" + src.substr(i + 1, open - i - 1) + "\"";
            const auto end = src.find(close, open + 1);
            const size_t stop = end == std::string::npos ? n : end + close.size();
            for (; i < stop; ++i) if (src[i] == '\n') out += '\n';
            out += ' ';
        } else if (c == '"' || (c == '\'' && (word_before(src, i).empty() ||
                                              char_prefix(word_before(src, i))))) {
            // String or character literal, prefixed ones (u8'a', L'a') included. Any
            // other ' right after an identifier character or digit is a digit separator
            // (1'000, 0xFF'FF).
            ++i;
            // A backslash escapes the next character, or continues the literal onto the
            // next line, whether that line ends in LF or CRLF.
            while (i < n && src[i] != c && src[i] != '\n') {
                if (src[i] != '\\') ++i;
                else if (i + 2 < n && src[i + 1] == '\r' && src[i + 2] == '\n') i += 3;
                else i += 2;
            }
            if (i < n && src[i] == c) ++i;
            out += ' ';
        } else {
            out += c;
            ++i;
        }
    }
    return out;
}

std::string id_of(const std::string& u_part) {   // "U_FILT_02" -> "U-FILT-02"
    std::string id = u_part;
    for (char& c : id) if (c == '_') c = '-';
    return id;
}

std::string underscored(const std::string& id) {   // "U-FILT-02" -> "U_FILT_02"
    std::string u = id;
    for (char& c : u) if (c == '-') c = '_';
    return u;
}

// What one test source file defines and runs.
struct Scan {
    std::set<std::string> run_ids;    // IDs of test functions that are defined and run
    std::set<std::string> not_run;    // test functions defined but never passed to RUN_TEST
    std::set<std::string> misnamed;   // test_ functions that don't follow test_U_<AREA>_<NN>_<name>
};

Scan scan_source(const std::string& src) {
    const std::string code = code_only(src);
    const std::regex any_test(R"(\bvoid\s+(test_\w*)\s*\()");
    const std::regex well_named(R"(test_(U_[A-Z]+_[0-9]+)_\w+)");
    const std::regex run(R"(\bRUN_TEST\s*\(\s*(test_U_\w+)\s*[,)])");
    std::set<std::string> run_names;
    for (std::sregex_iterator it(code.begin(), code.end(), run), end; it != end; ++it)
        run_names.insert((*it)[1]);
    Scan s;
    for (std::sregex_iterator it(code.begin(), code.end(), any_test), end; it != end; ++it) {
        const std::string name = (*it)[1];
        std::smatch m;
        if (!std::regex_match(name, m, well_named)) s.misnamed.insert(name);
        else if (run_names.count(name)) s.run_ids.insert(id_of(m[1]));
        else s.not_run.insert(name);
    }
    return s;
}

// The problems found in one scanned file, one per line, each line starting "\n  ".
std::string file_problems(const std::string& rel, const Scan& s) {
    std::string p;
    for (const auto& name : s.misnamed)
        p += "\n  " + rel + ": " + name + " does not follow the test name pattern "
             "test_U_<AREA>_<NN>_<name> (AREA in capital letters only, NN in digits, a "
             "name after it), e.g. test_U_FILT_02_braking_does_not_tilt for U-FILT-02, "
             "so it can't back a plan row: rename it, or drop the test_ prefix if it is "
             "not a test";
    for (const auto& name : s.not_run)
        p += "\n  " + rel + ": " + name + " is defined but no direct RUN_TEST(" + name +
             ") call in this file runs it: add one to the file's main(). The check reads "
             "RUN_TEST calls as text, so one inside a wrapper macro or in another file "
             "is not seen. If it is a helper, not a test, drop the test_ prefix";
    return p;
}

// U- rows of the plan: ID -> status (the last column).
std::map<std::string, std::string> plan_rows() {
    std::map<std::string, std::string> rows;
    std::istringstream in(read_file(project_dir() / ".." / "docs" / "test-plan.md"));
    const std::regex row(R"(^\| (U-[A-Z]+-[0-9]+) \|)");
    std::string line;
    while (std::getline(in, line)) {
        std::smatch m;
        if (!std::regex_search(line, m, row)) continue;
        const auto end = line.find_last_of('|');
        const auto start = line.find_last_of('|', end - 1);
        rows[m[1]] = trim(line.substr(start + 1, end - start - 1));
    }
    return rows;
}

bool not_automated_yet(const std::string& status) { return status == "–" || status == "-"; }

// The problems between the IDs of the tests that run and the plan's U- rows.
std::string plan_problems(const std::set<std::string>& ids,
                          const std::map<std::string, std::string>& rows) {
    std::string p;
    for (const auto& id : ids)
        if (!rows.count(id)) p += "\n  test uses " + id + ", which has no row in the plan";
    for (const auto& [id, status] : rows)
        if (!not_automated_yet(status) && !ids.count(id))
            p += "\n  plan row " + id + " says \"" + status + "\" but no test named test_" +
                 underscored(id) + "_<name> is run by a direct RUN_TEST call in its own file "
                 "(a RUN_TEST inside a wrapper macro is not seen)";
    return p;
}

}  // namespace

void setUp() {}
void tearDown() {}

void test_U_PLAN_01_plan_and_tests_agree() {
    const auto rows = plan_rows();
    TEST_ASSERT_TRUE_MESSAGE(rows.size() > 20, "could not read the U- rows of docs/test-plan.md");

    std::string problems;
    std::set<std::string> ids;
    for (const auto& e : fs::recursive_directory_iterator(project_dir() / "test")) {
        if (!e.is_regular_file() || e.path().extension() != ".cpp") continue;
        const Scan s = scan_source(read_file(e.path()));
        ids.insert(s.run_ids.begin(), s.run_ids.end());
        problems += file_problems(fs::relative(e.path(), project_dir()).generic_string(), s);
    }
    TEST_ASSERT_TRUE_MESSAGE(ids.count("U-PLAN-01") == 1, "the test scan found no tests");

    problems += plan_problems(ids, rows);
    TEST_ASSERT_TRUE_MESSAGE(problems.empty(), problems.c_str());
}

void test_U_PLAN_02_scan_counts_only_tests_that_run() {
    // Defined and run.
    Scan s = scan_source("void test_U_AA_01_x() {}\nint main() { RUN_TEST(test_U_AA_01_x); }\n");
    TEST_ASSERT_TRUE(s.run_ids.count("U-AA-01") == 1);
    TEST_ASSERT_TRUE(s.not_run.empty());

    // Defined, but its RUN_TEST line was forgotten.
    s = scan_source("void test_U_AA_01_x() {}\nvoid test_U_AA_02_y() {}\n"
                    "int main() { RUN_TEST(test_U_AA_01_x); }\n");
    TEST_ASSERT_TRUE(s.run_ids.count("U-AA-02") == 0);
    TEST_ASSERT_TRUE(s.not_run.count("test_U_AA_02_y") == 1);

    // A RUN_TEST that is commented out, or only text in a string, does not count.
    s = scan_source("void test_U_AA_03_z() {}\nint main() {\n"
                    "  // RUN_TEST(test_U_AA_03_z);\n"
                    "  /* RUN_TEST(test_U_AA_03_z); */\n"
                    "  puts(\"RUN_TEST(test_U_AA_03_z);\");\n}\n");
    TEST_ASSERT_TRUE(s.run_ids.empty());
    TEST_ASSERT_TRUE(s.not_run.count("test_U_AA_03_z") == 1);

    // A RUN_TEST for a longer name does not run the shorter one.
    s = scan_source("void test_U_AA_04_a() {}\nvoid test_U_AA_04_ab() {}\n"
                    "int main() { RUN_TEST(test_U_AA_04_ab); }\n");
    TEST_ASSERT_TRUE(s.not_run.count("test_U_AA_04_a") == 1);

    // A test definition inside a comment or string is not a test.
    s = scan_source("// void test_U_AA_05_c() {}\nconst char* t = \"void test_U_AA_06_d() {}\";\n");
    TEST_ASSERT_TRUE(s.run_ids.empty());
    TEST_ASSERT_TRUE(s.not_run.empty());

    // Raw strings: one ends only at its own delimiter, so a RUN_TEST after a )" or
    // between quotes inside it does not count, and one with a lone embedded quote
    // still ends there, so a real RUN_TEST after it counts.
    s = scan_source("void test_U_AA_07_e() {}\nvoid test_U_AA_08_f() {}\n"
                    "void test_U_AA_12_q() {}\nint main() {\n"
                    "  const char* r = R\"x()\" RUN_TEST(test_U_AA_07_e); )x\";\n"
                    "  const char* p = u8R\"(\" RUN_TEST(test_U_AA_12_q); \")\";\n"
                    "  const char* q = R\"(\")\"; RUN_TEST(test_U_AA_08_f);\n}\n");
    TEST_ASSERT_TRUE(s.not_run.count("test_U_AA_07_e") == 1);
    TEST_ASSERT_TRUE(s.not_run.count("test_U_AA_12_q") == 1);
    TEST_ASSERT_TRUE(s.run_ids.count("U-AA-08") == 1);

    // Escaped quotes stay inside their string; a string or line comment continued by
    // a backslash (LF or CRLF) hides the next line too; a prefixed quote character literal does not
    // open a string. None of these RUN_TESTs count.
    s = scan_source("void test_U_AA_13_j() {}\nvoid test_U_AA_15_l() {}\n"
                    "void test_U_AA_16_m() {}\nvoid test_U_AA_18_o() {}\n"
                    "void test_U_AA_19_p() {}\nvoid test_U_AA_20_r() {}\nint main() {\n"
                    "  puts(\"LF continued \\\n RUN_TEST(test_U_AA_19_p); \");\n"
                    "  puts(\"CRLF continued \\\r\n RUN_TEST(test_U_AA_20_r); \");\r\n"
                    "  // note, CRLF line end \\\r\n  RUN_TEST(test_U_AA_18_o);\r\n"
                    "  wchar_t w = L'\"'; puts(\"RUN_TEST(test_U_AA_13_j);\");\n"
                    "  // note \\\n  RUN_TEST(test_U_AA_15_l);\n"
                    "  puts(\"\\\" RUN_TEST(test_U_AA_16_m); \");\n}\n");
    TEST_ASSERT_TRUE(s.run_ids.empty());
    TEST_ASSERT_TRUE(s.not_run.size() == 6);

    // A prefixed quote character literal ends where it should, and an unterminated
    // literal stops at the end of its line: the RUN_TEST after each counts.
    s = scan_source("void test_U_AA_14_k() {}\nvoid test_U_AA_17_n() {}\nint main() {\n"
                    "  char8_t c = u8'\"'; RUN_TEST(test_U_AA_14_k);\n"
                    "#error 'unterminated\n  RUN_TEST(test_U_AA_17_n);\n}\n");
    TEST_ASSERT_TRUE(s.run_ids.count("U-AA-14") == 1);
    TEST_ASSERT_TRUE(s.run_ids.count("U-AA-17") == 1);

    // A quote character literal does not open a string, and a digit separator
    // (decimal or after a hex digit) does not open a character literal: the RUN_TEST
    // after each still counts.
    s = scan_source("void test_U_AA_09_g() {}\nvoid test_U_AA_10_h() {}\n"
                    "void test_U_AA_11_i() {}\nint main() {\n"
                    "  char c = '\"'; RUN_TEST(test_U_AA_09_g);\n"
                    "  int n = 1'000; RUN_TEST(test_U_AA_10_h);\n"
                    "  int m = 0xFF'FF; RUN_TEST(test_U_AA_11_i);\n}\n");
    TEST_ASSERT_TRUE(s.run_ids.count("U-AA-09") == 1);
    TEST_ASSERT_TRUE(s.run_ids.count("U-AA-10") == 1);
    TEST_ASSERT_TRUE(s.run_ids.count("U-AA-11") == 1);
    TEST_ASSERT_TRUE(s.not_run.empty());
}

void test_U_PLAN_03_misnamed_tests_and_messages() {
    // Names outside the pattern are reported, run or not, and never count for a row.
    Scan s = scan_source("void test_U_AA_01() {}\nvoid test_U_AA_02_() {}\n"
                         "void test_u_aa_03_x() {}\nvoid test_AA_04_x() {}\n"
                         "void test_U_A_B_05_x() {}\nvoid test_braking() {}\n"
                         "void test_U_aa_07_x() {}\nvoid test_U_I2C_08_x() {}\n"
                         "void test_U_AA_06_ok() {}\nint main() {\n"
                         "  RUN_TEST(test_U_AA_01); RUN_TEST(test_U_AA_02_);\n"
                         "  RUN_TEST(test_U_AA_06_ok);\n}\n");
    TEST_ASSERT_EQUAL(8, s.misnamed.size());
    for (const char* name : {"test_U_AA_01", "test_U_AA_02_", "test_u_aa_03_x", "test_AA_04_x",
                             "test_U_A_B_05_x", "test_braking", "test_U_aa_07_x", "test_U_I2C_08_x"})
        TEST_ASSERT_TRUE_MESSAGE(s.misnamed.count(name) == 1, name);
    TEST_ASSERT_TRUE(s.run_ids.size() == 1 && s.run_ids.count("U-AA-06") == 1);
    TEST_ASSERT_TRUE(s.not_run.empty());

    // Helpers and Unity's hooks that don't start with test_ are not tests.
    s = scan_source("void setUp() {}\nvoid tearDown() {}\nvoid check_U_AA_01() {}\n");
    TEST_ASSERT_TRUE(s.misnamed.empty() && s.not_run.empty() && s.run_ids.empty());

    // The messages name the file and the function, the pattern, and that the check
    // needs a direct RUN_TEST call (a wrapper macro is not seen).
    s = scan_source("#define RUN(t) RUN_TEST(t)\nvoid test_U_AA_07_w() {}\nvoid test_x() {}\n"
                    "int main() { RUN(test_U_AA_07_w); }\n");
    TEST_ASSERT_TRUE(s.not_run.count("test_U_AA_07_w") == 1);
    const std::string p = file_problems("test/t/a.cpp", s);
    TEST_ASSERT_TRUE(p.find("test/t/a.cpp: test_x does not follow the test name pattern "
                            "test_U_<AREA>_<NN>_<name> (AREA in capital letters only") !=
                     std::string::npos);
    TEST_ASSERT_TRUE(p.find("test/t/a.cpp: test_U_AA_07_w is defined but no direct "
                            "RUN_TEST(test_U_AA_07_w) call") != std::string::npos);
    TEST_ASSERT_TRUE(p.find("wrapper macro") != std::string::npos);
    TEST_ASSERT_TRUE(p.find("If it is a helper, not a test, drop the test_ prefix") !=
                     std::string::npos);
    const std::string q = plan_problems({"U-AA-09"}, {{"U-AA-09", "Pass"},
                                                      {"U-AA-10", "Pass (host)"},
                                                      {"U-AA-11", "–"}});
    TEST_ASSERT_TRUE(q.find("plan row U-AA-10 says \"Pass (host)\" but no test named "
                            "test_U_AA_10_<name> is run by a direct RUN_TEST call") !=
                     std::string::npos);
    TEST_ASSERT_TRUE(q.find("wrapper macro") != std::string::npos);
    TEST_ASSERT_TRUE(q.find("U-AA-09") == std::string::npos);
    TEST_ASSERT_TRUE(q.find("U-AA-11") == std::string::npos);
    TEST_ASSERT_TRUE(file_problems("x", scan_source("void test_U_AA_08_y() {}\n"
                                                    "int main() { RUN_TEST(test_U_AA_08_y); }\n"))
                         .empty());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_U_PLAN_01_plan_and_tests_agree);
    RUN_TEST(test_U_PLAN_02_scan_counts_only_tests_that_run);
    RUN_TEST(test_U_PLAN_03_misnamed_tests_and_messages);
    return UNITY_END();
}
