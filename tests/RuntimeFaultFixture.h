#pragma once

#include <multigauge/Runtime.h>
#include "MemoryFileSystem.h"

namespace mg::test {
inline constexpr const char* RuntimeFaultRoot = "/runtime-lifecycle-fixture-with-long-storage-root";

inline bool seedRuntimeDocuments(MemoryFileSystem& fs) {
    const std::string root = RuntimeFaultRoot;
    return fs.writeText(root + "/settings.json",
        R"({"version":1,"userColors":["#010203FF","#FF0000FF","#000000FF"],"activeFace":{"packageId":"saved","faceId":"main"}})") &&
        fs.writeText(root + "/sensors.json",
        R"({"version":1,"userValues":[{"id":"durable","name":"Durable","unitType":"percentage","minimum":0,"maximum":100}],"providers":[{"id":"saved-provider","type":"saved-type","enabled":true,"config":{}}],"bindings":[{"id":"saved-binding","providerId":"saved-provider","sensorId":"rpm","valueId":"durable","enabled":true,"priority":1,"staleAfterMs":100}]})") &&
        fs.writeText(root + "/controls.json", R"({"version":1,"bindings":[{"port":0,"action":"next"}]})") &&
        fs.writeText(root + "/packages/saved/manifest.json",
        R"({"name":"Saved","author":"A","description":"D","faces":[{"id":"main","name":"Main"}]})");
}

struct RuntimeFaultClock final : io::Time {
    std::chrono::microseconds elapsed() const override { return {}; }
};
} // namespace mg::test
