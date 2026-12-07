#include <doctest/doctest.h>
#include <multigauge/runtime/SavedRecordingReader.h>
#include <multigauge/runtime/RecordingManager.h>
#include "MemoryFileSystem.h"
TEST_CASE("core recording reader decodes finalized writer output") {
    mg::test::MemoryFileSystem fs;
    mg::RecordingManager writer(fs);
    mg::RecordingManager::Channel channel{"rpm","rpm",0,8000};
    REQUIRE(writer.start(std::span(&channel,1)) == mg::RecordingManager::Error::None);
    mg::RecordingManager::Sample sample{std::chrono::microseconds{20},0,1234,true};
    REQUIRE(writer.appendSamples(std::span(&sample,1)) == mg::RecordingManager::Error::None);
    REQUIRE(writer.stop(std::chrono::microseconds{30}) == mg::RecordingManager::Error::None);
    auto file=fs.open("/recordings/recording_000001.mgr",mg::io::FileMode::Read);
    REQUIRE(file);
    mg::SavedSamples page; mg::SavedRecordingBlock block;
    REQUIRE(mg::readSavedSamples(*file,0,page,block)==mg::SavedSamplesResult::Ok);
    REQUIRE(page.samples.size()==1);
    CHECK(page.samples[0].value==1234);CHECK(page.finalized);
}

