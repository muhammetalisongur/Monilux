#include <doctest.h>

#include <vector>

#include "core/reg_line.h"

using namespace monilux;

TEST_CASE("a value for reg.exe is quoted so that it arrives as it is") {
    CHECK(reg_add_line(L"Control Panel\\Desktop", L"AutoColorization", L"REG_DWORD", L"1") ==
          L"add \"HKCU\\Control Panel\\Desktop\" /v \"AutoColorization\" /t REG_DWORD /d \"1\" /f");
    // The unnamed value, a path with a variable, and nothing at all.
    CHECK(reg_add_line(L"Control Panel\\Cursors", nullptr, L"REG_SZ", L"Windows Black") == L"add \"HKCU\\Control Panel\\Cursors\" /ve /t REG_SZ /d \"Windows Black\" /f");
    CHECK(reg_add_line(L"K", L"Arrow", L"REG_SZ", L"%SystemRoot%\\cursors\\a b.cur") == L"add \"HKCU\\K\" /v \"Arrow\" /t REG_SZ /d \"%SystemRoot%\\cursors\\a b.cur\" /f");
    CHECK(reg_add_line(L"K", L"Arrow", L"REG_SZ", L"") == L"add \"HKCU\\K\" /v \"Arrow\" /t REG_SZ /d \"\" /f");
}

TEST_CASE("a backslash at the end or a quote inside does not end the value early") {
    CHECK(reg_add_line(L"K", L"n", L"REG_SZ", L"C:\\folder\\") == L"add \"HKCU\\K\" /v \"n\" /t REG_SZ /d \"C:\\folder\\\\\" /f");
    CHECK(reg_add_line(L"K", L"n", L"REG_SZ", L"a\"b") == L"add \"HKCU\\K\" /v \"n\" /t REG_SZ /d \"a\\\"b\" /f");
    CHECK(reg_add_line(L"K", L"n", L"REG_SZ", L"a\\\"b") == L"add \"HKCU\\K\" /v \"n\" /t REG_SZ /d \"a\\\\\\\"b\" /f");
}

TEST_CASE("removing a value, and bytes as digits") {
    CHECK(reg_delete_line(L"Software\\Microsoft\\Windows\\DWM", L"ColorPrevalence") == L"delete \"HKCU\\Software\\Microsoft\\Windows\\DWM\" /v \"ColorPrevalence\" /f");
    CHECK(reg_delete_line(L"K", nullptr) == L"delete \"HKCU\\K\" /ve /f");
    const std::vector<std::uint8_t> bytes{0x00, 0x0A, 0xFF, 0x43};
    CHECK(hex_digits(bytes) == L"000AFF43");
}
