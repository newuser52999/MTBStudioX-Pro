#include "mtbx/hi/sha256.hpp"
#include <array>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>
using namespace mtbx::hi::identity;
int main() {
    if(sha256_hex("")!="e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") return 1;
    if(sha256_hex("abc")!="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") return 2;
    if(sha256_hex("The quick brown fox jumps over the lazy dog")!="d7a8fbb307d7809469ca9abcb0082e4f8d5651e46d3cdb762d02d0bf37c9e592") return 3;
    if(sha256_hex("The quick brown fox jumps over the lazy dog.")!="ef537f25c895bfa782526529a9b63d97aa631564d5d789c2b765448c8635fb6c") return 4;
    std::string multi(1000u,'a');
    if(sha256_hex(multi)!="41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3") return 5;
    const std::array<std::uint8_t,3> raw{0u,1u,2u};
    if(to_hex(sha256(raw))!="ae4b3280e56e2faf83f414a6e3dabe9d5fbe18976544c05fed121accb85b53fc") return 6;
    std::cout<<"sha256_tests: 6 known-answer checks passed\n";
    return 0;
}
