// scoring-runner.cpp: acfx_a_type_encoder_scoring, the C1-C6 scoring run of the A-type encoder lab
// (host-side tool, not core code; not registered with ctest).
//
// Models: plan docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-scoring.md, Tasks 2 and 3:
//   acfx_a_type_encoder_scoring --jobs N --output <path> [--sample K] [--engine lab|realtime]
//     every run of run-list.h (or every K-th, for the determinism check) on N workers, longest
//     first; then the all-off renders C2 needs at levels the all-off jobs did not reach, and the
//     loop-solve diagnostic; the report (report-writer.h) written to <path>;
//   acfx_a_type_encoder_scoring --speedup
//     Task 3, Step 1: one fixed set of 16 C3 stock runs (1 kHz, −50 to −35 dBV) at 1, 2, 4, 6 and
//     8 jobs; speed-up T1/Tj and per-thread efficiency T1/(j·Tj);
//   acfx_a_type_encoder_scoring --benchmark --jobs N --efficiency E
//     Task 3, Step 2, decision 5 (a): per class, every 10th run (at least 5) timed on one thread;
//     the class's cost = mean × count; the serial total; the projected wall time: the
//     longest-first schedule of every run's estimated time (its class's mean per unit of estimated
//     cost × its own estimated cost) over N workers, divided by E (Step 1's efficiency at N), plus
//     the limiter tables, each worker's meter factorisations and the loop diagnostic.
//   The limiter tables are built once before any worker starts and shared read-only (plan A,
//   decision 4). Each worker owns its encoder and a cache of band-limited meters keyed by
//   frequency, warmed at its start for every window the settling rule can ask for, and kept across
//   its runs. Any EncoderStatus failure stops the run with an error naming the run and the failure.
//   Provenance (operator, 2026-12-16, after Task 3): the build stamps git HEAD and the dirty state
//   of core/, CMakeLists.txt, this tool and the fixtures (provenance-stamp.cmake); a scoring run
//   takes them again and opens its output before any worker starts, and refuses to run if they
//   differ from the stamp. The report's header states WARM and the solver tolerances. For C1's
//   magnitude and C3's gain the verdict is the agreement-only count (stock and studio trick).
//   --engine (real-time engine plan, Task 9): lab (the default) or realtime (RealtimeEncoder at its
//   own options and default path; its string tables built once before the pool, beside the
//   limiter tables); for --jobs and --benchmark. The report header's solver line names the engine.
//   --engine effect (core effect plan, Task 6): the runs through ATypeEncoderEffect
//   (run-execution.h); runs at rates the effect does not support (C6 at 64 samples per cycle for
//   5 kHz, 320 kHz) are left out and counted in the header, and their C6 cells are left out of
//   the comparison (as a sample run's are).
// Omits: the gate's decision (Task 3, Step 3: the operator's, from the printed projection).
// Reference: tools/a-type-encoder-research/scripts/plausibility.ts.

#include "a-type-encoder-scoring/provenance-stamp.h"
#include "a-type-encoder-scoring/report-writer.h"
#include "a-type-encoder-scoring/run-pool.h"
#include "primitives/a-type-encoder/a-type-encoder-card-parameters.h"
#include "primitives/a-type-encoder/a-type-encoder-filter-tables.h"
#include "primitives/a-type-encoder/a-type-encoder-summing-tables.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <atomic>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace sc = acfx::tools::a_type_encoder_scoring;
namespace gen = acfx::a_type_encoder::generated;
using Clock = std::chrono::steady_clock;

namespace {

double since(Clock::time_point t0) { return std::chrono::duration<double>(Clock::now() - t0).count(); }

struct Args {
    std::map<std::string, std::string> values;
    std::set<std::string> flags;
    bool has(const std::string& k) const { return values.count(k) != 0 || flags.count(k) != 0; }
    std::string required(const std::string& k) const {
        const auto it = values.find(k);
        if (it == values.end()) throw std::invalid_argument("missing required flag " + k);
        return it->second;
    }
};

Args parse(int argc, char** argv) {
    Args a;
    const std::set<std::string> valued{"--jobs", "--output", "--sample", "--efficiency", "--engine"};
    const std::set<std::string> bare{"--benchmark", "--speedup"};
    for (int i = 1; i < argc; ++i) {
        const std::string k = argv[i];
        if (valued.count(k) != 0) {
            if (i + 1 >= argc) throw std::invalid_argument("flag " + k + " needs a value");
            a.values[k] = argv[++i];
        } else if (bare.count(k) != 0) {
            a.flags.insert(k);
        } else {
            throw std::invalid_argument("unknown argument " + k);
        }
    }
    return a;
}

std::string shell(const std::string& command) {
    FILE* p = popen(command.c_str(), "r");
    if (p == nullptr) throw std::runtime_error("cannot run: " + command);
    std::string out;
    char buffer[256];
    while (std::fgets(buffer, sizeof buffer, p) != nullptr) out += buffer;
    if (pclose(p) != 0) throw std::runtime_error("command failed: " + command);
    while (!out.empty() && (out.back() == '\n' || out.back() == ' ')) out.pop_back();
    return out;
}

// The commit line of the report header. git HEAD and the dirty state over the build stamp's paths
// are taken now and must equal the stamp taken when the binary was built: a binary built from
// another tree than the one it names is refused.
std::string provenanceLine() {
    namespace bp = sc::build_provenance;
    const std::string dir = ACFX_SOURCE_DIR;
    const std::string head = shell("git -C '" + dir + "' rev-parse HEAD");
    const std::string dirty = shell("git -C '" + dir + "' status --porcelain -- " + bp::kPaths);
    if (head != bp::kHead) {
        throw std::runtime_error("the binary was built at " + std::string(bp::kHead) + " but HEAD is now " + head +
                                 ": rebuild before scoring");
    }
    if (dirty != bp::kPorcelain) {
        throw std::runtime_error("the working tree under " + std::string(bp::kPaths) +
                                 " differs from its state when the binary was built: rebuild before scoring");
    }
    return dirty.empty() ? head : head + " (with uncommitted changes under " + bp::kPaths + ")";
}

sc::EngineKind engineOf(const Args& args) {
    if (!args.has("--engine")) return sc::EngineKind::lab;
    const std::string e = args.required("--engine");
    if (e == "lab") return sc::EngineKind::lab;
    if (e == "realtime") return sc::EngineKind::realtime;
    if (e == "effect") return sc::EngineKind::effect;
    throw std::invalid_argument("--engine must be lab, realtime or effect, not " + e);
}

std::string solverLine(sc::EngineKind engine, std::int64_t rescuedSamples = 0, std::size_t leftOut = 0) {
    const auto& t = acfx::a_type_encoder::kReferenceSolverTolerances;
    if (engine == sc::EngineKind::effect) {
        const acfx::a_type_encoder::RealtimeNewtonOptions o;
        return std::string("Engine: effect (ATypeEncoderEffect, one channel, every control at its reference position, 1-sample blocks, "
                           "engine path ") +
               (acfx::a_type_encoder::vectorPathAvailable() ? "automatic: AVX2 four-band" : "automatic: scalar") +
               "; input x/k as float, pin 4 = float output times k, tp33 and pin 8 from its engine's taps); Newton step tolerance " +
               sc::shortNumber(o.stepToleranceV) + " V, at most " + std::to_string(o.maxIterations) + " iterations; " +
               std::to_string(rescuedSamples) + (rescuedSamples == 1 ? " sample" : " samples") + " rescued over the scoring. " +
               std::to_string(leftOut) +
               " runs at rates the effect does not support (it runs 44.1 to 192 kHz) were not run, so C6 at 64 samples per "
               "cycle is compared at 1 kHz only; the 5 kHz cells at 320 kHz are covered by the engine's own scoring run "
               "(realtime-engine-scores.txt, verdicts equal to the lab's; operator, 2026-12-17).";
    }
    if (engine == sc::EngineKind::realtime) {
        const acfx::a_type_encoder::RealtimeNewtonOptions o;
        return std::string("Engine: realtime (RealtimeEncoder, path ") +
               (acfx::a_type_encoder::vectorPathAvailable() ? "automatic: AVX2 four-band" : "automatic: scalar") +
               "); Newton step tolerance " + sc::shortNumber(o.stepToleranceV) + " V, at most " +
               std::to_string(o.maxIterations) + " iterations, line trust region " + (o.lineTrustRegion ? "on" : "off") +
               "; string tables two-resolution to 700 V; the rescue (the full joint system, design §4b) at most " +
               std::to_string(o.rescueMaxIterations) + " iterations, " + std::to_string(rescuedSamples) +
               (rescuedSamples == 1 ? " sample" : " samples") + " rescued over the scoring.";
    }
    return std::string("Engine: lab. Solver: WARM ") + (t.warmStartLaterTrials ? "on" : "off") + " (warmStartLaterTrials = " +
           (t.warmStartLaterTrials ? "true" : "false") + "); loop tolerance " + sc::shortNumber(t.loopToleranceV) +
           " V, at most " + std::to_string(t.loopMaxEvaluations) + " evaluations; detector Newton step tolerance " +
           sc::shortNumber(t.newtonStepToleranceV) + " V, at most " + std::to_string(t.newtonMaxIterations) +
           " iterations (kReferenceSolverTolerances).";
}

std::string loadAverage() {
    std::ifstream in("/proc/loadavg");
    std::string a, b, c;
    in >> a >> b >> c;
    return a + " " + b + " " + c;
}

sc::FilterBandLimits limits48k() {
    const auto& g = gen::kBandLimit48kHz;
    return {g.inputLowPass, {g.band[0], g.band[1], g.band[2], g.band[3]}};
}

// Every window length the settling rule can ask for at each frequency, factored up front.
double warmMeters(sc::WorkerContext& ctx, const std::set<double>& frequencies) {
    const Clock::time_point t0 = Clock::now();
    for (double f : frequencies) {
        sc::BandLimitedWindowMeter& m = ctx.meter(f);
        for (double nominal : sc::stopsFor(f)) {
            const double stop = sc::cycleBoundaryAtOrBefore(nominal, f);
            const std::vector<double> zeros(sc::samplesNeededFor(stop, sc::kScoringRateHz), 0.0);
            m.windowRms(zeros, stop, sc::kWindowCycles);
            m.windowRms(zeros, stop - sc::kWindowCycles / f, sc::kWindowCycles);
        }
    }
    return since(t0);
}

std::set<double> meterFrequencies(const std::vector<sc::Run>& runs) {
    std::set<double> out;
    for (const sc::Run& r : runs) {
        if (r.kind != sc::RunKind::c6Step) out.insert(r.frequencyHz);
    }
    return out;
}

struct Setup {
    sc::EngineKind engine = sc::EngineKind::lab;
    sc::ScoringInputs inputs;
    acfx::a_type_encoder::LimiterTables tables;
    acfx::a_type_encoder::StringTables strings;
    double tablesSeconds = 0;
    std::set<double> frequencies;
};

void prepareSetup(Setup& s) {
    const std::string dir = ACFX_A_TYPE_ENCODER_REFERENCE_DIR;
    s.inputs.fixtures = sc::loadReferenceFixtures(dir);
    s.inputs.c2 = sc::loadFixture(dir + "/C2.json");
    s.inputs.c5 = sc::loadFixture(dir + "/C5.json");
    s.inputs.runs = sc::buildRunList(s.inputs.fixtures);
    s.inputs.results.assign(s.inputs.runs.size(), std::nullopt);
    s.inputs.limits48k = limits48k();
    const Clock::time_point t0 = Clock::now();
    s.tables.build();
    if (s.engine != sc::EngineKind::lab) s.strings.build();
    s.tablesSeconds = since(t0);
    s.frequencies = meterFrequencies(s.inputs.runs);
    std::fprintf(stderr, "%zu runs; engine %s; tables built in %.3f s\n", s.inputs.runs.size(), sc::engineName(s.engine),
                 s.tablesSeconds);
}

sc::WorkerContext makeContext(const Setup& s, double* warmSeconds = nullptr) {
    sc::WorkerContext ctx;
    ctx.tables = &s.tables;
    ctx.strings = &s.strings;
    ctx.engine = s.engine;
    const double w = warmMeters(ctx, s.frequencies);
    if (warmSeconds != nullptr) *warmSeconds = w;
    return ctx;
}

// The generated headers' model fingerprint or coefficient hash; the three headers must agree.
std::string generatedStamp(bool fingerprint) {
    namespace cp = gen::card_parameters_stamps;
    namespace ft = gen::filter_tables_stamps;
    namespace st = gen::summing_tables_stamps;
    const std::string a = fingerprint ? cp::kModelFingerprint : cp::kCoefficientSha256;
    const std::string b = fingerprint ? ft::kModelFingerprint : ft::kCoefficientSha256;
    const std::string c = fingerprint ? st::kModelFingerprint : st::kCoefficientSha256;
    if (a != b || a != c) throw std::runtime_error("the generated headers' stamps differ");
    return a;
}

const std::vector<double> kLoopLevels{-60, -40, -30, -20, 0, 9.5};

int runScoring(const Args& args) {
    const std::size_t jobs = std::stoul(args.required("--jobs"));
    const std::string output = args.required("--output");
    const std::size_t sampleStep = args.has("--sample") ? std::stoul(args.required("--sample")) : 0;
    const Clock::time_point t0 = Clock::now();
    const std::string provenance = provenanceLine();
    std::ofstream out(output);
    if (!out) throw std::runtime_error("cannot write " + output);
    Setup s;
    s.engine = engineOf(args);
    prepareSetup(s);
    sc::ScoringInputs& in = s.inputs;
    // One context per worker, built and warmed on its thread in the first phase, reused after.
    std::vector<std::unique_ptr<sc::WorkerContext>> slots(jobs);
    std::atomic<std::size_t> nextSlot{0};
    const auto contextFor = [&] {
        std::unique_ptr<sc::WorkerContext>& p = slots[nextSlot.fetch_add(1)];
        if (!p) p = std::make_unique<sc::WorkerContext>(makeContext(s));
        return p.get();
    };
    in.sample = sampleStep != 0;
    std::set<std::size_t> chosen;
    std::size_t leftOut = 0;
    for (std::size_t i : sc::everyKth(in.runs.size(), sampleStep == 0 ? 1 : sampleStep)) {
        if (s.engine == sc::EngineKind::effect && !sc::effectSupportsRate(in.runs[i].sampleRateHz)) {
            ++leftOut;
            continue;
        }
        chosen.insert(i);
    }
    in.runsLeftOut = leftOut != 0;
    std::vector<std::size_t> order;
    for (std::size_t i : sc::longestFirstOrder(in.runs)) {
        if (chosen.count(i) != 0) order.push_back(i);
    }
    sc::runPool<sc::RunResult, sc::WorkerContext*>(
        jobs, order, in.results, contextFor,
        [&](sc::WorkerContext* ctx, std::size_t i) { return sc::executeRun(*ctx, in.runs[i]); },
        [&](std::size_t i) { return in.runs[i].name(); },
        [&](std::size_t done) {
            if (done % 25 == 0 || done == order.size()) {
                std::fprintf(stderr, "%zu/%zu runs, %.0f s\n", done, order.size(), since(t0));
            }
        });
    // The all-off renders C2's D needs at levels the all-off jobs did not reach.
    std::map<double, const sc::SmallSignalResult*> allOffJobs;
    for (const sc::Run& r : in.runs) {
        if (r.kind == sc::RunKind::smallSignal && r.variant == "direct-path" && in.results[r.index].has_value()) {
            allOffJobs[r.frequencyHz] = &std::get<sc::SmallSignalResult>(*in.results[r.index]);
        }
    }
    std::vector<std::pair<double, double>> extra;
    for (const sc::Run& r : in.runs) {
        if (r.kind != sc::RunKind::smallSignal || (r.variant != "stock" && r.variant != "studio-trick")) continue;
        if (!in.results[r.index].has_value() || allOffJobs.count(r.frequencyHz) == 0) continue;
        const auto& o = std::get<sc::SmallSignalResult>(*in.results[r.index]).outcome;
        if (!o.accepted || allOffJobs[r.frequencyHz]->levels.count(*o.levelDbv) != 0) continue;
        if (std::find(extra.begin(), extra.end(), std::make_pair(r.frequencyHz, *o.levelDbv)) == extra.end()) {
            extra.emplace_back(r.frequencyHz, *o.levelDbv);
        }
    }
    std::vector<std::optional<sc::SmallSignalLevel>> extraResults(extra.size());
    std::vector<std::size_t> extraOrder(extra.size());
    for (std::size_t i = 0; i < extra.size(); ++i) extraOrder[i] = i;
    if (!extra.empty()) {
        nextSlot = 0;
        sc::runPool<sc::SmallSignalLevel, sc::WorkerContext*>(
            jobs, extraOrder, extraResults, contextFor,
            [&](sc::WorkerContext* ctx, std::size_t i) {
                return sc::renderSmallSignalLevel(*ctx, {false, false, false, false}, extra[i].first, extra[i].second);
            },
            [&](std::size_t i) { return "all-off small-signal render at " + sc::shortNumber(extra[i].first) + " Hz"; });
    }
    for (std::size_t i = 0; i < extra.size(); ++i) in.extraAllOff[extra[i]] = *extraResults[i];
    // The loop-solve diagnostic.
    std::vector<std::optional<sc::LoopDiagnostic>> loops(kLoopLevels.size());
    std::vector<std::size_t> loopOrder{0, 1, 2, 3, 4, 5};
    nextSlot = 0;
    sc::runPool<sc::LoopDiagnostic, sc::WorkerContext*>(
        jobs, loopOrder, loops, contextFor,
        [&](sc::WorkerContext* ctx, std::size_t i) { return sc::loopDiagnostic(*ctx, kLoopLevels[i]); },
        [&](std::size_t i) { return "loop diagnostic at " + sc::shortNumber(kLoopLevels[i]) + " dBV"; });

    std::int64_t rescuedSamples = 0;
    for (auto& slot : slots) {
        if (!slot) continue;
        slot->tallyRescues();
        rescuedSamples += slot->rescuedSamples;
    }
    sc::ReportWriter w;
    sc::ReportHeader h{provenance, generatedStamp(true), generatedStamp(false),
                       sc::bandLimitCutoffHz(sc::MeasuredPath::pin10ToPin4, {true, true, true, true}, in.limits48k),
                       sc::bandLimitCutoffHz(sc::MeasuredPath::correctionTaps, {true, true, true, true}, in.limits48k),
                       sc::bandLimitCutoffHz(sc::MeasuredPath::correctionTaps, {false, false, true, true}, in.limits48k),
                       sampleStep, solverLine(s.engine, rescuedSamples, leftOut)};
    if (s.engine == sc::EngineKind::realtime)
        h.subject = "Adopted model through the real-time engine (RealtimeEncoder, core/primitives/a-type-encoder)";
    if (s.engine == sc::EngineKind::effect)
        h.subject = "Adopted model through the core effect (ATypeEncoderEffect, core/effects/a-type-encoder)";
    w.header(h);
    const std::vector<sc::CurveCheck> c1 = sc::checkC1(in);
    w.check(c1[0], true, true);  // magnitude: the agreement-only count is the verdict
    w.check(c1[1], true);
    for (const auto& c : sc::checkC2(in)) w.check(c, true);
    for (const auto& c : sc::checkC5(in)) w.check(c, true);
    const std::vector<sc::CurveCheck> c3 = sc::checkC3(in);
    w.check(c3[0], true, true);  // gain: the agreement-only count is the verdict
    w.check(c3[1], true);
    for (const std::string v : {"stock", "studio-trick", "direct-path"}) w.c3ByLevel(c3[0], v);
    for (const auto& c : sc::checkC4(in)) w.check(c, true);
    w.c6(sc::checkC6(in, true));
    w.c6(sc::checkC6(in, false));
    std::vector<sc::LoopDiagnostic> loopRows;
    for (const auto& l : loops) loopRows.push_back(*l);
    w.loopSolve(loopRows, acfx::a_type_encoder::kReferenceSolverTolerances.loopToleranceV,
                s.engine == sc::EngineKind::realtime
                    ? "Joint solve (the real-time engine's Newton, line and detector together): iterations per sample, stock at 1 kHz, 1 s"
                    : "");
    w.summary();
    char last[160];
    std::snprintf(last, sizeof last, "Jobs %zu; limiter tables built in %.3f s; run time %.0f s.", jobs, s.tablesSeconds,
                  since(t0));
    w.line(last);
    out << w.text();
    out.close();
    if (!out) throw std::runtime_error("cannot write " + output);
    std::fprintf(stderr, "wrote %s (%zu extra all-off renders)\n", output.c_str(), extra.size());
    return 0;
}

// One context per worker for a fixed set of runs, timed over the pool.
double wallTime(const Setup& s, const std::vector<std::size_t>& runs, std::size_t jobs) {
    std::vector<std::optional<sc::RunResult>> results(s.inputs.runs.size());
    std::set<double> freqs;
    for (std::size_t i : runs) freqs.insert(s.inputs.runs[i].frequencyHz);
    // Warm each worker's meters before the clock starts: a worker per job, built up front.
    std::vector<sc::WorkerContext> contexts(jobs);
    for (sc::WorkerContext& c : contexts) {
        c.tables = &s.tables;
        warmMeters(c, freqs);
    }
    std::atomic<std::size_t> nextContext{0};
    const Clock::time_point t0 = Clock::now();
    sc::runPool<sc::RunResult, sc::WorkerContext*>(
        jobs, runs, results, [&] { return &contexts[nextContext.fetch_add(1)]; },
        [&](sc::WorkerContext* ctx, std::size_t i) { return sc::executeRun(*ctx, s.inputs.runs[i]); },
        [&](std::size_t i) { return s.inputs.runs[i].name(); });
    return since(t0);
}

int runSpeedup() {
    Setup s;
    prepareSetup(s);
    std::vector<std::size_t> set;
    for (const sc::Run& r : s.inputs.runs) {
        if (r.criterion == "C3" && r.variant == "stock" && r.frequencyHz == 1000.0 && r.levelDbv >= -50 &&
            r.levelDbv <= -35) {
            set.push_back(r.index);
        }
    }
    if (set.size() != 16) throw std::logic_error("speed-up set: expected 16 runs, found " + std::to_string(set.size()));
    std::printf("Speed-up on 16 C3 stock runs (1 kHz, -50 to -35 dBV); load average %s\n", loadAverage().c_str());
    double t1 = 0;
    for (std::size_t j : {1, 2, 4, 6, 8}) {
        const double t = wallTime(s, set, j);
        if (j == 1) t1 = t;
        std::printf("  %zu jobs: wall %.2f s, speed-up %.3f, per-thread efficiency %.3f, throughput %.3f runs/s\n", j, t,
                    t1 / t, t1 / (static_cast<double>(j) * t), 16.0 / t);
        std::fflush(stdout);
    }
    std::printf("Load average after: %s\n", loadAverage().c_str());
    return 0;
}

int runBenchmark(const Args& args) {
    const std::size_t jobs = std::stoul(args.required("--jobs"));
    const double efficiency = std::stod(args.required("--efficiency"));
    if (!(efficiency > 0 && efficiency <= 1)) throw std::invalid_argument("--efficiency must lie in (0, 1]");
    Setup s;
    s.engine = engineOf(args);
    prepareSetup(s);
    const std::vector<sc::Run>& runs = s.inputs.runs;
    std::printf("Benchmark (decision 5 (a)); load average %s\n", loadAverage().c_str());
    double warm = 0;
    sc::WorkerContext ctx = makeContext(s, &warm);
    std::map<std::string, std::vector<std::size_t>> classes;
    for (const sc::Run& r : runs) classes[r.runClass].push_back(r.index);
    std::map<std::string, double> perCost;  // seconds per unit of estimated cost
    double serial = 0;
    std::printf("%-18s %6s %6s %10s %10s %12s\n", "class", "runs", "sample", "mean s", "max s", "serial s");
    for (const auto& [name, members] : classes) {
        const std::size_t step = members.size() / 10 >= 5 ? 10 : std::max<std::size_t>(1, members.size() / 5);
        double sum = 0, max = 0, costSum = 0;
        std::size_t n = 0;
        for (std::size_t k = 0; k < members.size(); k += step) {
            const Clock::time_point t0 = Clock::now();
            sc::executeRun(ctx, runs[members[k]]);
            const double t = since(t0);
            sum += t;
            max = std::max(max, t);
            costSum += runs[members[k]].estimatedCost;
            ++n;
        }
        double classCost = 0;
        for (std::size_t i : members) classCost += runs[i].estimatedCost;
        perCost[name] = sum / costSum;
        const double classSerial = perCost[name] * classCost;
        serial += classSerial;
        std::printf("%-18s %6zu %6zu %10.3f %10.3f %12.1f\n", name.c_str(), members.size(), n, sum / static_cast<double>(n),
                    max, classSerial);
        std::fflush(stdout);
    }
    // Longest-first schedule of the estimated run times over the workers.
    std::vector<double> workers(jobs, 0.0);
    for (std::size_t i : sc::longestFirstOrder(runs)) {
        *std::min_element(workers.begin(), workers.end()) += perCost[runs[i].runClass] * runs[i].estimatedCost;
    }
    const double makespan = *std::max_element(workers.begin(), workers.end());
    const Clock::time_point l0 = Clock::now();
    sc::WorkerContext loopCtx;
    loopCtx.tables = &s.tables;
    for (double level : kLoopLevels) sc::loopDiagnostic(loopCtx, level);
    const double loops = since(l0);
    const double wall = makespan / efficiency + warm / efficiency + s.tablesSeconds +
                        loops / efficiency / static_cast<double>(std::min<std::size_t>(jobs, kLoopLevels.size()));
    std::printf("Serial total %.1f s; limiter tables %.3f s; meter factorisations per worker %.2f s; loop diagnostic %.1f s serial\n",
                serial, s.tablesSeconds, warm, loops);
    std::printf("Longest-first makespan over %zu jobs %.1f s; per-thread efficiency %.3f (Step 1)\n", jobs, makespan, efficiency);
    std::printf("Projected wall time %.0f s (gate 1500 s)\n", wall);
    std::printf("Load average after: %s\n", loadAverage().c_str());
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        const Args args = parse(argc, argv);
        if (args.has("--speedup")) return runSpeedup();
        if (args.has("--benchmark")) return runBenchmark(args);
        return runScoring(args);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "acfx_a_type_encoder_scoring: %s\n", e.what());
        return 1;
    }
}
