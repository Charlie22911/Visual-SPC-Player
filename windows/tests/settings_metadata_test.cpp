#include "model/Settings.h"
#include "backend/spc_metadata.h"
#include "test_check.h"
#include <array>
#include <cstring>
#include <limits>
using namespace visual_spc;
int main() {
    Settings settings;
    auto copy = parseSettings(serializeSettings(settings));
    CHECK(copy.mode == 0 && copy.volume == 0.8f && copy.seconds == 5);

    CHECK(!copy.smoothPresentation);
    settings.smoothPresentation = true;
    CHECK(parseSettings(serializeSettings(settings)).smoothPresentation);
    auto legacyPresentation = settingsJson(settings);
    legacyPresentation["native"].erase("smoothPresentation");
    CHECK(!parseSettings(legacyPresentation.dump()).smoothPresentation);
    legacyPresentation["native"]["smoothPresentation"] = "yes";
    bool invalidMode = false;
    try { parseSettings(legacyPresentation.dump()); } catch (...) { invalidMode = true; }
    CHECK(invalidMode);

    CHECK(copy.displayDivisor == 1);
    settings.rate = 0;
    for (unsigned divisor : {2u, 3u, 4u}) {
        settings.displayDivisor = divisor;
        const auto exported = settingsJson(settings);
        CHECK(exported["settings"]["visualizerRate"] == "display");
        CHECK(parseSettings(exported.dump()).displayDivisor == divisor);
    }
    auto previousSettings = settingsJson(settings);
    previousSettings["native"].erase("displayDivisor");
    CHECK(parseSettings(previousSettings.dump()).displayDivisor == 1);
    previousSettings["native"]["displayDivisor"] = 0;
    bool invalidDivisor = false;
    try { parseSettings(previousSettings.dump()); } catch (...) { invalidDivisor = true; }
    CHECK(invalidDivisor);
    settings.mode = 1; settings.dataBits = true; settings.xorData = true; settings.waterfall = true;
    copy = parseSettings(serializeSettings(settings));
    CHECK(copy.mode == 1 && copy.dataBits && copy.xorData && copy.waterfall);
    for(int sampling=0;sampling<3;++sampling) {
        settings.mapSampling=sampling; settings.waterfallSampling=sampling; settings.waterfallTemporal=true;
        CHECK(parseSettings(serializeSettings(settings)).waterfallSampling==sampling);
        CHECK(parseSettings(serializeSettings(settings)).waterfallTemporal);
        CHECK(parseSettings(serializeSettings(settings)).mapSampling==sampling);
    }
    settings.spectrogram=true; settings.waterfallTemporalMs=150;
    settings.spectrumPalette=1; settings.spectrumDifference=true; settings.spectrumPreset=4; settings.spectrumFft=16384; settings.spectrumHop=2048;
    settings.spectrumFrequencyScale=SpectrumFrequencyScale::Mel;
    auto spectrumSettings=parseSettings(serializeSettings(settings));
    CHECK(spectrumSettings.spectrumFrequencyScale==SpectrumFrequencyScale::Mel);
    auto legacySpectrum=settingsJson(settings);
    legacySpectrum["native"].erase("spectrumFrequencyScale");
    CHECK(parseSettings(legacySpectrum.dump()).spectrumFrequencyScale==SpectrumFrequencyScale::Linear);
    CHECK(spectrumSettings.spectrumPalette==1);
    CHECK(spectrumSettings.spectrumDifference && spectrumSettings.spectrumPreset==4 && spectrumSettings.spectrumFft==16384 && spectrumSettings.spectrumHop==2048);

    CHECK(parseSettings(serializeSettings(settings)).spectrogram);
    CHECK(parseSettings(serializeSettings(settings)).waterfallTemporalMs==150);
    auto extension=settingsJson(settings);
    extension.erase("native"); CHECK(parseSettings(extension.dump()).mapSampling==0);
    extension["native"]={{"mapSampling","future"}}; CHECK(parseSettings(extension.dump()).mapSampling==0);
    extension["native"]["mapSampling"]=17;
    bool badType=false; try { parseSettings(extension.dump()); } catch(...) { badType=true; } CHECK(badType);
    auto legacy = settingsJson(settings);
    legacy["version"] = 1; legacy["settings"]["mode"] = "bits";
    copy = parseSettings(legacy.dump());
    CHECK(copy.mode == 1 && copy.dataBits && !copy.xorData && !copy.waterfall);
    legacy["version"] = 2; legacy["settings"]["mode"] = "xor";
    copy = parseSettings(legacy.dump());
    CHECK(copy.mode == 1 && copy.xorData && !copy.dataBits);
    auto invalid = settingsJson(settings); invalid["settings"]["volume"] = 5;
    bool rejected = false;
    try { parseSettings(invalid.dump()); } catch (...) { rejected = true; }
    CHECK(rejected);
    invalid = settingsJson(settings); invalid["settings"]["dataUnit"] = "word";
    rejected = false; try { parseSettings(invalid.dump()); } catch (...) { rejected = true; }
    CHECK(rejected);
    std::array<uint8_t, 256> header{};
    const char signature[] = "SNES-SPC700 Sound File Data v0.30";
    std::memcpy(header.data(), signature, sizeof(signature) - 1);
    header[0x21] = header[0x22] = header[0x23] = 0x1a; header[0x24] = 0x1e;
    std::memcpy(header.data() + 0x9e, "01/01/2000", 10);
    std::memcpy(header.data() + 0xa9, "1 2", 3);
    std::memcpy(header.data() + 0xac, "00123", 5);
    spc_metadata_t metadata{};
    CHECK(spc_metadata_parse(header.data(), header.size(), &metadata));
    CHECK(!metadata.binary_id666 && metadata.song_seconds == 0 && metadata.fade_milliseconds == 123);
    header[0x21] = 0;
    CHECK(!spc_metadata_parse(header.data(), header.size(), &metadata));
}
