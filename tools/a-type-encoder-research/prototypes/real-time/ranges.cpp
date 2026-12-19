#include "bench.h"
using namespace proto;
namespace lab = acfx::labs::a_type_encoder;
using L = lab::DetectorLayout<lab::DriveNode::splitter>;
using LabComp = lab::BandCompressor<lab::DetectorCircuit<lab::DriveNode::splitter>>;
int main() {
    lab::LimiterTables lt; lt.build();
    auto inputs = burstSet(std::string(FIXTURE));
    for (auto& s : stressSet(48000.0)) inputs.push_back(s);
    double maxDl = 0;
    double mn[5] = {1e9,1e9,1e9,1e9,1e9}, mx[5] = {-1e9,-1e9,-1e9,-1e9,-1e9};
    for (auto& in : inputs) {
        LabComp c; c.prepare(in.band, 48000, lt, lab::kReferenceSolverTolerances);
        double prevL = NAN;
        for (double x : in.x) {
            c.step(x);
            { const double L0 = c.detector().committedSolution()[L::line]; if (std::isfinite(prevL)) maxDl = std::max(maxDl, std::fabs(L0 - prevL)); prevL = L0; }
            const auto& X = c.detector().committedSolution();
            const double v[5] = {X[L::tp67] - X[L::tp66], X[L::tp65] - X[L::line], X[L::anode1] - X[L::tp67], X[L::anode2] - X[L::tp67], X[L::tp66] - X[L::tp65]};
            for (int k = 0; k < 5; ++k) { mn[k] = std::min(mn[k], v[k]); mx[k] = std::max(mx[k], v[k]); }
        }
    }
    std::printf("max |dline| per sample %.4f V\n", maxDl);
    const char* names[5] = {"pre p-q", "attack t-l", "d1", "d2", "vbe"};
    for (int k = 0; k < 5; ++k) std::printf("%-10s %.4f .. %.4f\n", names[k], mn[k], mx[k]);
}
