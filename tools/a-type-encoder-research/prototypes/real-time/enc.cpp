// Whole-encoder comparison: lab::Encoder vs the same encoder with R6x compressors (the lab's own
// filters and summing networks). pin 10 tone bursts at 48/64/320 kHz plus the fixture step.
#include "bench.h"
#include "r6x.h"
#include "joint.h"
#include "labs/a-type-encoder/encoder.h"
using namespace proto;
namespace gen = acfx::labs::a_type_encoder::generated;

class ProtoEncoder {
public:
    void prepare(double rate, const lab::LimiterTables& lt, const StringTables& st, R6xOptions o) {
        const gen::RateFilterTables* f = nullptr; const gen::RateSummingTables* s = nullptr;
        for (const auto& r : gen::kFilterTables) if (r.sampleRateHz == rate) f = &r;
        for (const auto& r : gen::kSummingTables) if (r.sampleRateHz == rate) s = &r;
        if (!f || !s) throw std::invalid_argument("no tables at this rate");
        int cfg = -1;
        for (int c = 0; c < gen::kLineConfigurationCount; ++c) { bool all = true; for (int b = 0; b < 4; ++b) all = all && gen::kLineConfigurationBandsOn[c][b]; if (all) cfg = c; }
        lp_.prepare(f->inputLowPass);
        for (int b = 0; b < 4; ++b) { bf_[b].prepare(f->bandFilter[b]); 
#ifdef USE_JOINT
            { JointOptions jo; jo.newtonTolV = 1e-12; c_[b].prepare(b + 1, rate, lt, jo); } }
#else
            c_[b].prepare(b + 1, rate, lt, st, o); }
#endif
        line_.prepare(s->line[cfg]); add_.prepare(s->addition);
        li_ = s->line[cfg].line; p8_ = s->addition.pin8; t61_ = s->addition.tp61;
    }
    lab::EncoderTaps processSample(double pin10) {
        const double v33 = lp_.step(pin10);
        double ys[4];
        for (int b = 0; b < 4; ++b) ys[b] = c_[b].step(bf_[b].step(v33));
        line_.step(ys);
        const double li = line_.voltage(li_);
        add_.step(&li);
        return {v33, add_.voltage(p8_), gen::kOutputSumGain * (v33 + gen::kOutputSumRecordScale * add_.voltage(t61_))};
    }
    double controlVolts(int band) const { return c_[band - 1].controlVolts(); }
    bool ok() const { for (auto& c : c_) if (!c.ok()) return false; return true; }
private:
    lab::GeneratedFilter lp_, bf_[4];
#ifdef USE_JOINT
    JointCompressor c_[4];
#else
    R6xCompressor c_[4];
#endif
    lab::SummingStepper line_, add_;
    int li_ = 0, p8_ = 0, t61_ = 0;
};

struct Case { std::string name; double rate; std::vector<double> x; };

int main(int argc, char** argv) {
    const double seconds = argc > 1 ? std::atof(argv[1]) : 0.24;
    const bool include320 = argc > 2 ? std::atoi(argv[2]) != 0 : true;
    lab::LimiterTables lt; lt.build();
    StringTables st; st.build(lab::detectorElementsForBand(1), getenv("STEP") ? std::atof(getenv("STEP")) : 2e-3);
    if (getenv("ATT40")) { const auto e1 = lab::detectorElementsForBand(1); const double h = getenv("STEP") ? std::atof(getenv("STEP")) : 2e-3; st.attack.build(e1.attackString, -1, 40, h); }
    if (getenv("WIDE")) { const auto e1 = lab::detectorElementsForBand(1); st.pre.build(e1.preString, -60, 60, 2e-3); st.attack.build(e1.attackString, -60, 60, 2e-3); st.release.build(e1.releaseString, -60, 60, 2e-3); }
    R6xOptions o; o.newtonTolV = argc > 3 ? std::atof(argv[3]) : 1e-7; o.pivot = argc > 4 && std::atoi(argv[4]); o.fastBjt = !getenv("SLOWBJT"); o.fastGain = !getenv("SLOWGAIN");
    const char* only = argc > 5 ? argv[5] : nullptr;
    std::vector<Case> cases;
    {
        const js::Document doc = js::loadFile(std::string(FIXTURE));
        cases.push_back({"fixture step 48k", 48000, js::asDoubleArray(js::member(js::member(doc, "step", "f"), "pin10", "s"), "p")});
    }
    std::vector<double> rates = {48000, 64000};
    if (include320) rates.push_back(320000);
    for (double rate : rates)
        for (double f : {100.0, 1000.0, 5000.0, 15000.0})
            for (double lv : {-50.0, -30.0, -10.0, 0.0, 9.5}) {
                const std::size_t n = std::size_t(seconds * rate), half = std::size_t(0.03 * rate);
                std::vector<double> x(n);
                for (std::size_t i = 0; i < n; ++i) x[i] = ((i / half) % 2 == 0) ? peakOf(lv) * std::sin(2 * M_PI * f * i / rate) : 0.0;
                char nm[64]; std::snprintf(nm, sizeof nm, "%3.0fk %5.0fHz %+5.1f", rate / 1000, f, lv);
                cases.push_back({nm, rate, x});
            }
    double totLab[3] = {0}, totR[3] = {0}, n[3] = {0}, worstR[3] = {0}, worstL[3] = {0};
    double maxEps = 0, maxDb = 0, maxDeg = 0, maxDv = 0; bool allOk = true;
    for (const auto& c : cases) {
        if (only && c.name.find(only) == std::string::npos) continue;
        const int ri = c.rate == 48000 ? 0 : c.rate == 64000 ? 1 : 2;
        lab::Encoder L; L.prepare(c.rate, {true, true, true, true}, lt, lab::kReferenceSolverTolerances);
        ProtoEncoder P; P.prepare(c.rate, lt, st, o);
        std::vector<double> yl(c.x.size()), yp(c.x.size());
        double dv = 0, tl = 0, tp = 0, wl = 0, wp = 0;
        for (std::size_t i = 0; i < c.x.size(); ++i) {
            auto t0 = std::chrono::steady_clock::now();
            const auto a = L.processSample(c.x[i]);
            auto t1 = std::chrono::steady_clock::now();
            const auto b = P.processSample(c.x[i]);
            auto t2 = std::chrono::steady_clock::now();
            const double dl = std::chrono::duration<double>(t1 - t0).count(), dp = std::chrono::duration<double>(t2 - t1).count();
            tl += dl; tp += dp; wl = std::max(wl, dl); wp = std::max(wp, dp);
            yl[i] = a.pin4; yp[i] = b.pin4;
            for (int band = 1; band <= 4; ++band) {
                const double e = std::fabs(L.controlVolts(band) - P.controlVolts(band));
                if (only && e > 1e-6 && e > dv * 1.5) std::printf("  band %d sample %zu lab %.9f proto %.9f d %.2e\n", band, i, L.controlVolts(band), P.controlVolts(band), e);
                dv = std::max(dv, e);
            }
        }
        double pk = 0, md = 0;
        for (std::size_t i = 0; i < yl.size(); ++i) { pk = std::max(pk, std::fabs(yl[i])); md = std::max(md, std::fabs(yl[i] - yp[i])); }
        const double eps = md / pk;
        const bool ok = L.status().ok() && P.ok() && std::isfinite(eps);
        allOk = allOk && ok;
        maxEps = std::max(maxEps, eps); maxDv = std::max(maxDv, dv);
        totLab[ri] += tl; totR[ri] += tp; n[ri] += c.x.size(); worstR[ri] = std::max(worstR[ri], wp); worstL[ri] = std::max(worstL[ri], wl);
        std::printf("%-24s lab %6.2f  proto %5.2f us/sample (x%4.1f)  worst lab %6.1f proto %5.1f us  pin4 eps %.2e  dVc %.2e %s\n",
                    c.name.c_str(), 1e6 * tl / c.x.size(), 1e6 * tp / c.x.size(), tl / tp, 1e6 * wl, 1e6 * wp, eps, dv, ok ? "" : "FAIL");
    }
    const char* rn[3] = {"48 kHz", "64 kHz", "320 kHz"};
    const double rv[3] = {48000, 64000, 320000};
    for (int r = 0; r < 3; ++r) if (n[r] > 0)
        std::printf("%s: whole encoder lab %.2f us/sample (%.0f%% core), proto %.3f us/sample = %.1f%% of a core; worst sample lab %.1f proto %.1f us (%.0f sample periods)\n",
                    rn[r], 1e6 * totLab[r] / n[r], 100 * rv[r] * totLab[r] / n[r], 1e6 * totR[r] / n[r], 100 * rv[r] * totR[r] / n[r], 1e6 * worstL[r], 1e6 * worstR[r], worstR[r] * rv[r]);
#ifdef TRACK_RANGES
    std::printf("committed ranges: pre %.3f..%.3f attack %.3f..%.3f release %.3f..%.3f V\n", gMin[0], gMax[0], gMin[1], gMax[1], gMin[2], gMax[2]);
#endif
    std::printf("FIDELITY pin4 eps %.3e = %.2e dB, %.2e deg; control volts %.2e V; all ok %d\n", maxEps, 20 * std::log10(1 + maxEps), std::asin(std::min(1.0, maxEps)) * 180 / M_PI, maxDv, allOk);
}
