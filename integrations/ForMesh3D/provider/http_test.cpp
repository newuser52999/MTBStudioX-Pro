#include "http.hpp"
#include <cassert>
using namespace mtb::formesh;
int main() {
    assert(make_provider().probe()==State::Disabled);
    assert(http_get("http://example.com",std::chrono::milliseconds(100)).status==0);
    assert(http_get("http://localhost:7842.evil.invalid/",std::chrono::milliseconds(100)).status==0);
    assert(http_get("http://localhost:7842/openapi.json",std::chrono::milliseconds(0)).status==0);
    // Unit tests never require a live service.
}
