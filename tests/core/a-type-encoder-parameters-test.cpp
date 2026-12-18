// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-parameters-test.cpp: the A-type encoder lab's generated headers checked against
// the vendored data they come from (plan docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md,
// Task 4).
//
// Models: every raw card value in a-type-encoder-card-parameters.h against its card-values.json
//   entry and every gain-law field against gain-law-fit.json, exactly; the derived scalars
//   recomputed here from the raw values by the formulas written below; the stamps of the three
//   headers and of the reference fixture against each other and against sha256 of the vendored
//   files; every generated digital filter's a[0] = 1 and its poles inside the unit circle (a Jury
//   test written here).
// Omits: the filter and summing tables' values themselves (they come from the reference's own
//   design and are proved equal by the generator's --check and by the equivalence tests, Task 14);
//   any comparison with the card's measured behaviour.
// Reference: the generator tools/a-type-encoder-research/scripts/cpp-reference*.ts and the vendored
//   docs/a-type-encoder/research/data/{card-values,gain-law-fit}.json.

#include <doctest/doctest.h>

#include "primitives/a-type-encoder/a-type-encoder-card-parameters.h"
#include "primitives/a-type-encoder/a-type-encoder-filter-tables.h"
#include "primitives/a-type-encoder/a-type-encoder-summing-tables.h"
#include "support/a-type-encoder-json.h"
#include "support/sha256.h"

#include <cmath>
#include <cstring>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

namespace gen = acfx::a_type_encoder::generated;
namespace js = acfx::test_support::json;

const std::string kResearchDataDir = ACFX_A_TYPE_ENCODER_RESEARCH_DATA_DIR;
const std::string kFixtureDir = ACFX_A_TYPE_ENCODER_FIXTURE_DIR;

// card-values.json as designator -> value; a duplicate designator is an error.
std::map<std::string, double> loadCardValues() {
    const js::Document doc = js::loadFile(kResearchDataDir + "/card-values.json");
    const js::Document& entries = js::asArray(js::member(doc, "entries", "card-values.json"), "card-values.json entries");
    std::map<std::string, double> values;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const std::string context = "card-values.json entries[" + std::to_string(i) + "]";
        const std::string designator = js::stringMember(entries[i], "designator", context);
        if (!values.emplace(designator, js::doubleMember(entries[i], "value", context)).second) {
            throw std::runtime_error("card-values.json: duplicate designator " + designator);
        }
    }
    return values;
}

double cardValue(const std::map<std::string, double>& values, const std::string& designator) {
    const auto it = values.find(designator);
    if (it == values.end()) throw std::runtime_error("card-values.json has no designator " + designator);
    return it->second;
}

// gain-law-fit.json's entry for one band (1-4).
js::Document gainLawFor(const js::Document& fit, int band) {
    const js::Document& bands = js::asArray(js::member(fit, "bands", "gain-law-fit.json"), "gain-law-fit.json bands");
    for (const js::Document& entry : bands) {
        if (js::integerMember(entry, "band", "gain-law-fit.json bands[]") == band) return entry;
    }
    throw std::runtime_error("gain-law-fit.json has no band " + std::to_string(band));
}

bool bitEqual(double a, double b) {
    return std::memcmp(&a, &b, sizeof(double)) == 0;
}

bool withinRelative(double got, double want, double tolerance) {
    return std::fabs(got - want) <= tolerance * std::fabs(want);
}

double parallel(double a, double b) {
    return a * b / (a + b);
}

// The Jury stability test in its step-down form: A(z) = a[0] + a[1]·z^-1 + ... + a[N]·z^-N has
// every root of z^N·A(z) strictly inside the unit circle iff each reflection coefficient
// k_m = a_m/a_0 of the successive step-down polynomials A_{m-1} = (A_m − k_m·z^-m·A_m(1/z))/(1 − k_m²)
// has |k_m| < 1 (Jury's table, row pairs m = N..1).
bool juryStable(std::vector<double> a) {
    for (std::size_t m = a.size() - 1; m >= 1; --m) {
        const double a0 = a[0];
        for (double& c : a) c /= a0;
        const double k = a[m];
        if (!(std::fabs(k) < 1.0)) return false;
        std::vector<double> next(m);
        for (std::size_t i = 0; i < m; ++i) next[i] = (a[i] - k * a[m - i]) / (1.0 - k * k);
        a = next;
    }
    return true;
}

void checkFilterTable(const gen::DigitalFilterTable& t, double rateHz, const std::string& name) {
    INFO(name);
    CHECK(bitEqual(t.sampleRateHz, rateHz));
    REQUIRE(t.order >= 1);
    REQUIRE(t.order <= gen::kMaxFilterOrder);
    CHECK(bitEqual(t.a[0], 1.0));
    for (int i = t.order + 1; i <= gen::kMaxFilterOrder; ++i) {
        CHECK(bitEqual(t.a[i], 0.0));
        CHECK(bitEqual(t.b[i], 0.0));
    }
    std::vector<double> a(t.a, t.a + t.order + 1);
    CHECK(juryStable(a));
}

struct DesignatedField {
    double gen::BandParameters::*field;
    const char* prefix;  // "R" or "C"
    const char* suffix;  // the designator's last two digits
};

const DesignatedField kDesignatedFields[] = {
    {&gen::BandParameters::r33, "R", "33"}, {&gen::BandParameters::r34, "R", "34"},
    {&gen::BandParameters::c08, "C", "08"}, {&gen::BandParameters::c09, "C", "09"},
    {&gen::BandParameters::r35, "R", "35"}, {&gen::BandParameters::r36, "R", "36"},
    {&gen::BandParameters::r37, "R", "37"}, {&gen::BandParameters::c10, "C", "10"},
    {&gen::BandParameters::r40, "R", "40"}, {&gen::BandParameters::c06, "C", "06"},
    {&gen::BandParameters::r38, "R", "38"}, {&gen::BandParameters::r39, "R", "39"},
    {&gen::BandParameters::r10, "R", "10"}, {&gen::BandParameters::r11, "R", "11"},
    {&gen::BandParameters::r12, "R", "12"}, {&gen::BandParameters::r25, "R", "25"},
    {&gen::BandParameters::r26, "R", "26"}, {&gen::BandParameters::r28, "R", "28"},
    {&gen::BandParameters::r06, "R", "06"}, {&gen::BandParameters::r07, "R", "07"},
    {&gen::BandParameters::r08, "R", "08"}, {&gen::BandParameters::r19, "R", "19"},
    {&gen::BandParameters::r20, "R", "20"}, {&gen::BandParameters::mixingResistorOhm, "R", "09"},
};

}  // namespace

TEST_SUITE("a-type-encoder parameters") {

TEST_CASE("the test's SHA-256 reproduces the FIPS 180-4 known answers") {
    using acfx::test_support::sha256Hex;
    CHECK(sha256Hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(sha256Hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(sha256Hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
          "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    CHECK(sha256Hex(std::string(1000000, 'a')) ==
          "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

TEST_CASE("the test's Jury test separates known stable and unstable denominators") {
    CHECK(juryStable({1.0, -0.5}));
    CHECK_FALSE(juryStable({1.0, -1.1}));
    CHECK(juryStable({1.0, 0.4, -0.45}));  // (1 − 0.5 z^-1)(1 + 0.9 z^-1)
    // A complex pair at radius r, angle 1 rad: 1 − 2r·cos(1)·z^-1 + r²·z^-2.
    CHECK(juryStable({1.0, -2.0 * 0.95 * std::cos(1.0), 0.95 * 0.95}));
    CHECK_FALSE(juryStable({1.0, -2.0 * 1.05 * std::cos(1.0), 1.05 * 1.05}));
    CHECK_FALSE(juryStable({1.0, -2.0, 1.0}));  // a double pole on the circle
}

TEST_CASE("every raw card value in the parameter header equals its card-values.json entry") {
    const std::map<std::string, double> card = loadCardValues();
    for (const gen::BandParameters& p : gen::kBandParameters) {
        const std::string b = std::to_string(p.band);
        for (const DesignatedField& f : kDesignatedFields) {
            const std::string designator = std::string(f.prefix) + b + f.suffix;
            INFO(designator);
            CHECK(bitEqual(p.*(f.field), cardValue(card, designator)));
        }
        CHECK(bitEqual(p.rail38, cardValue(card, "rail_3v8")));
        CHECK(bitEqual(p.rail32, cardValue(card, "rail_3v2")));
        CHECK(bitEqual(p.rail91, cardValue(card, "rail_9v1")));
    }
    CHECK(bitEqual(gen::kDiode1N914.is, cardValue(card, "1N914.IS")));
    CHECK(bitEqual(gen::kDiode1N914.n, cardValue(card, "1N914.N")));
    CHECK(bitEqual(gen::kDiode1N914.rs, cardValue(card, "1N914.RS")));
    CHECK(bitEqual(gen::kDiode1N914.isr, 0.0));  // diode.ts: the 1N914 has no recombination term
    CHECK(bitEqual(gen::kDiode1N914.nr, 1.0));
    CHECK(bitEqual(gen::kDiodeSfd108.is, cardValue(card, "SFD108.IS")));
    CHECK(bitEqual(gen::kDiodeSfd108.n, cardValue(card, "SFD108.N")));
    CHECK(bitEqual(gen::kDiodeSfd108.rs, cardValue(card, "SFD108.RS")));
    CHECK(bitEqual(gen::kDiodeSfd108.isr, cardValue(card, "SFD108.ISR")));
    CHECK(bitEqual(gen::kDiodeSfd108.nr, cardValue(card, "SFD108.NR")));
    CHECK(bitEqual(gen::kQn09.is, cardValue(card, "BC169.IS")));
    CHECK(bitEqual(gen::kQn09.nf, cardValue(card, "BC169.NF")));
    CHECK(bitEqual(gen::kQn09.bf, cardValue(card, "BC169.BF")));
    CHECK(bitEqual(gen::kQn09.ise, cardValue(card, "BC169.ISE")));
    CHECK(bitEqual(gen::kQn09.ne, cardValue(card, "BC169.NE")));
}

TEST_CASE("every gain-law field in the parameter header equals its gain-law-fit.json value") {
    const js::Document fit = js::loadFile(kResearchDataDir + "/gain-law-fit.json");
    for (const gen::BandParameters& p : gen::kBandParameters) {
        INFO("band " << p.band);
        const js::Document law = gainLawFor(fit, p.band);
        const std::string ctx = "gain-law-fit.json band " + std::to_string(p.band);
        const js::Document& context = js::member(law, "context", ctx);
        const js::Document& gateScale = js::member(law, "gateScale", ctx);
        const js::Document& sourceVolts = js::member(law, "sourceVolts", ctx);
        const js::Document& baselineVgs = js::member(context, "baselineVgs", ctx + ".context");
        CHECK(bitEqual(p.r0Ohm, js::doubleMember(law, "r0Ohm", ctx)));
        CHECK(bitEqual(p.pinchOffV, js::doubleMember(law, "pinchOffV", ctx)));
        CHECK(bitEqual(p.seriesOhm, js::doubleMember(law, "seriesOhm", ctx)));
        CHECK(bitEqual(p.gateScaleQn01, js::doubleMember(gateScale, "qn01", ctx + ".gateScale")));
        CHECK(bitEqual(p.gateScaleQn02, js::doubleMember(gateScale, "qn02", ctx + ".gateScale")));
        CHECK(bitEqual(p.sourceVoltsQn01, js::doubleMember(sourceVolts, "qn01", ctx + ".sourceVolts")));
        CHECK(bitEqual(p.sourceVoltsQn02, js::doubleMember(sourceVolts, "qn02", ctx + ".sourceVolts")));
        CHECK(bitEqual(p.baselineControlV, js::doubleMember(context, "baselineControlV", ctx + ".context")));
        CHECK(bitEqual(p.baselineVgsQn01, js::doubleMember(baselineVgs, "qn01", ctx + ".baselineVgs")));
        CHECK(bitEqual(p.baselineVgsQn02, js::doubleMember(baselineVgs, "qn02", ctx + ".baselineVgs")));
        CHECK(bitEqual(p.baselineGainDb1k, js::doubleMember(context, "baselineGainDb1k", ctx + ".context")));
    }
}

TEST_CASE("the derived scalars equal their formulas applied to the raw values") {
    constexpr double kRelative = 1e-15;
    for (const gen::BandParameters& p : gen::kBandParameters) {
        INFO("band " << p.band);
        CHECK(withinRelative(p.theveninEb, p.rail91 * p.r38 / (p.r38 + p.r39), kRelative));
        CHECK(withinRelative(p.rb, parallel(p.r38, p.r39), kRelative));
        CHECK(withinRelative(p.leakOhm, p.r10 + parallel(p.r11, p.r12), kRelative));
        CHECK(withinRelative(p.detectorWeightInput, p.r25 / (p.r25 + p.r26), kRelative));
        CHECK(withinRelative(p.detectorWeightOutput, p.r26 / (p.r25 + p.r26), kRelative));
        CHECK(withinRelative(p.amplifierGain, p.r28 / parallel(p.r25, p.r26), kRelative));
        CHECK(withinRelative(p.gateScaleQn02, p.r10 / (p.r10 + parallel(p.r11, p.r12)), kRelative));
        CHECK(withinRelative(p.gainCorrection, std::pow(10.0, -0.97 / 20.0), kRelative));
        CHECK(withinRelative(p.limiterRthOhm, parallel(p.r19, p.r20), kRelative));
        CHECK(withinRelative(p.sourceVoltsQn01, p.gateScaleQn01 * p.baselineControlV - p.baselineVgsQn01, kRelative));
        CHECK(withinRelative(p.sourceVoltsQn02, p.gateScaleQn02 * p.baselineControlV - p.baselineVgsQn02, kRelative));
        CHECK(bitEqual(p.gateScaleQn01, 1.0));
    }
    // diode.ts: THERMAL_VOLTAGE = (BOLTZMANN · NOMINAL_KELVIN)/ELECTRON_CHARGE with these constants.
    CHECK(bitEqual(gen::kBoltzmann, 1.380649e-23));
    CHECK(bitEqual(gen::kElectronCharge, 1.602176634e-19));
    CHECK(bitEqual(gen::kNominalKelvin, 300.15));
    CHECK(bitEqual(gen::kThermalVoltage, (1.380649e-23 * 300.15) / 1.602176634e-19));
}

TEST_CASE("the headers' and the fixture's stamps agree, and the data hashes match the files") {
    namespace cp = gen::card_parameters_stamps;
    namespace ft = gen::filter_tables_stamps;
    namespace st = gen::summing_tables_stamps;
    const std::string fingerprint = cp::kModelFingerprint;
    const std::string generator = cp::kGeneratorSha256;
    const std::string coefficients = cp::kCoefficientSha256;
    const std::string cardValues = cp::kCardValuesSha256;
    const std::string gainLawFit = cp::kGainLawFitSha256;

    CHECK(fingerprint == "077f13213db8e0f0");  // the reference the plan names (b02c2eb)
    CHECK(fingerprint == ft::kModelFingerprint);
    CHECK(fingerprint == st::kModelFingerprint);
    CHECK(generator == ft::kGeneratorSha256);
    CHECK(generator == st::kGeneratorSha256);
    CHECK(coefficients == ft::kCoefficientSha256);
    CHECK(coefficients == st::kCoefficientSha256);
    CHECK(cardValues == ft::kCardValuesSha256);
    CHECK(cardValues == st::kCardValuesSha256);
    CHECK(gainLawFit == ft::kGainLawFitSha256);
    CHECK(gainLawFit == st::kGainLawFitSha256);

    using acfx::test_support::sha256Hex;
    CHECK(cardValues == sha256Hex(js::readFileBytes(kResearchDataDir + "/card-values.json")));
    CHECK(gainLawFit == sha256Hex(js::readFileBytes(kResearchDataDir + "/gain-law-fit.json")));

    const js::Document fixture = js::loadFile(kFixtureDir + "/adopted-model-reference.json");
    CHECK(js::stringMember(fixture, "format", "fixture") == "acfx a-type-encoder adopted-model reference");
    const js::Document& stamps = js::member(fixture, "stamps", "fixture");
    CHECK(js::stringMember(stamps, "modelFingerprint", "fixture.stamps") == fingerprint);
    CHECK(js::stringMember(stamps, "generatorSha256", "fixture.stamps") == generator);
    CHECK(js::stringMember(stamps, "coefficientSha256", "fixture.stamps") == coefficients);
    CHECK(js::stringMember(stamps, "cardValuesSha256", "fixture.stamps") == cardValues);
    CHECK(js::stringMember(stamps, "gainLawFitSha256", "fixture.stamps") == gainLawFit);
}

TEST_CASE("every generated filter has a[0] = 1 and its poles inside the unit circle") {
    for (int r = 0; r < gen::kGeneratedRateCount; ++r) {
        const gen::RateFilterTables& rate = gen::kFilterTables[r];
        const double hz = gen::kGeneratedRatesHz[r];
        CHECK(bitEqual(rate.sampleRateHz, hz));
        const std::string at = " at " + std::to_string(hz) + " Hz";
        checkFilterTable(rate.inputLowPass, hz, "input low-pass" + at);
        for (int b = 0; b < 4; ++b) {
            checkFilterTable(rate.bandFilter[b], hz, "band " + std::to_string(b + 1) + " filter" + at);
            checkFilterTable(rate.makeup[b], hz, "band " + std::to_string(b + 1) + " make-up" + at);
        }
    }
}

}  // TEST_SUITE
