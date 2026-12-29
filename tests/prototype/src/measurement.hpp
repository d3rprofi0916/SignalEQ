#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace lab {
constexpr double pi = 3.14159265358979323846;
constexpr double amplitude = 0.001; // -60 dBFS per sine, before the hardware volume control
constexpr int frequencies[] = {250, 1000, 3500, 1700};
constexpr int channels = 2, tones = 4, blocks = 10;
constexpr int pilot = 2, witness = 3;
struct Frame { float v[channels]; };
static_assert(sizeof(Frame) == 8);

inline void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
inline bool supported(unsigned rate) {
    return rate == 44100 || rate == 48000 || rate == 96000 || rate == 192000;
}
inline double db(double a) { return 20 * std::log10(std::max(a, 1.e-9)); }
inline double fade(unsigned n, unsigned rate) {
    return (1.0 - std::cos(pi * std::min(1.0, double(n) / (rate * 0.04)))) * 0.5;
}

// Both sources are periodic every 20 ms at all supported sample rates.
class Generator {
    std::vector<float> cycle;
    unsigned index = 0;
public:
    Generator(unsigned rate, bool target) : cycle(rate / 50) {
        require(supported(rate), "Unbekannte Rate");
        for (unsigned n = 0; n < cycle.size(); ++n) {
            double value = 0;
            for (int k = 0; k < tones; ++k)
                if ((k != witness) == target)
                    value += amplitude * std::sin(2*pi*frequencies[k]*n/rate);
            cycle[n] = float(value);
        }
    }
    Frame next(double gain = 1) {
        float s = float(cycle[index] * gain);
        index = (index + 1) % cycle.size();
        return {{s, s}};
    }
};

// RBJ cookbook, transposed direct form II. The pilot null is a dry-path detector.
class Biquad {
    double b0, b1, b2, a1, a2, z1 = 0, z2 = 0;
public:
    Biquad(unsigned rate, double hz, double q, bool notch) {
        double w = 2*pi*hz/rate, alpha = std::sin(w)/(2*q);
        double A = notch ? 1 : std::pow(10., -12./40);
        double a0 = 1 + alpha/A;
        b0 = (notch ? 1 : 1 + alpha*A)/a0;
        b1 = a1 = -2*std::cos(w)/a0;
        b2 = (notch ? 1 : 1 - alpha*A)/a0;
        a2 = (1 - alpha/A)/a0;
    }
    double process(double x) {
        double y = b0*x + z1;
        z1 = b1*x - a1*y + z2;
        z2 = b2*x - a2*y;
        return y;
    }
};
class Filter {
    Biquad cut, nullPilot;
public:
    explicit Filter(unsigned rate) : cut(rate, 1000, 2, false), nullPilot(rate, 3500, 4, true) {}
    float process(float s) {
        require(std::isfinite(s) && std::abs(s) <= .0035, "Prozesspegel unplausibel");
        double out = nullPilot.process(cut.process(s));
        require(std::isfinite(out) && std::abs(out) <= .004, "Ausgangssperre: Pegelgrenze");
        return float(out);
    }
};

// For an independent check, use the frequency-warped analog magnitude formula,
// not the filter coefficients. Only evaluated for the 250 and 1000 Hz probes.
inline double expected(unsigned rate, int k) {
    double w = std::tan(pi*frequencies[k]/rate);
    auto d = [&](double f, double q) {
        double ratio = w / std::tan(pi*f/rate);
        return q * (ratio - 1/ratio);
    };
    double p = d(1000,2), n = d(3500,4), g = std::pow(10., -12./20);
    return 10*std::log10((p*p + g)/(p*p + 1/g) * n*n/(n*n + 1));
}

struct Range {
    double lo = 1e6, hi = -1e6, sum = 0;
    void add(double d) {
        lo = std::min(lo, d);
        hi = std::max(hi, d);
        sum += d;
    }
    double mean() const { return sum / blocks; }
    bool within(double ref, double tolerance) const {
        return lo >= ref - tolerance && hi <= ref + tolerance;
    }
};
struct Channel {
    Range level[tones];
    Range residual;
    double peak = 0;
};
struct Reading {
    Channel ch[channels];
    unsigned count = 0;
    bool complete() const { return count == blocks; }
};

// Coherent 100 ms blocks. Store only scalar sums and extrema, never samples.
// Both channels and ALL ten windows have to satisfy the thresholds.
class Meter {
    struct Accumulator {
        double x[tones]{}, y[tones]{}, power = 0;
    } accum[channels]{};
    struct Basis { double c[tones], s[tones]; };
    std::vector<Basis> table;
    unsigned index = 0;
    Reading reading{};
public:
    explicit Meter(unsigned rate) : table(rate/10) {
        require(supported(rate), "Rate fuer Analyse ungueltig");
        for (unsigned i=0; i<table.size(); ++i)
            for (int k=0; k<tones; ++k) {
                double w = 2*pi*frequencies[k]*i/rate;
                table[i].c[k] = std::cos(w);
                table[i].s[k] = std::sin(w);
            }
    }
    void reset() {
        reading = {};
        index = 0;
        for (auto& a : accum) a = {};
    }
    const Reading& result() const { return reading; }
    void add(const Frame& f) {
        if (reading.complete()) return;
        const Basis& b = table[index];
        for (int c=0; c<channels; ++c) {
            double v = f.v[c];
            require(std::isfinite(v) && std::abs(v) <= .01, "Fremdsignal oder ungueltiger Pegel");
            auto& a = accum[c];
            auto& r = reading.ch[c];
            r.peak = std::max(r.peak, std::abs(v));
            a.power += v*v;
            for (int k=0; k<tones; ++k) {
                a.x[k] += v*b.c[k];
                a.y[k] += v*b.s[k];
            }
        }
        if (++index != table.size()) return;
        for (int c=0; c<channels; ++c) {
            auto& a = accum[c];
            auto& r = reading.ch[c];
            double rest = a.power/index;
            for (int k=0; k<tones; ++k) {
                double amp = 2*std::hypot(a.x[k],a.y[k])/index;
                r.level[k].add(db(amp));
                rest -= amp*amp/2;
            }
            r.residual.add(db(std::sqrt(std::max(0.,rest))));
            a = {};
        }
        index = 0;
        ++reading.count;
    }
};

enum class Phase { baseline, diverted, filtered, restored };
inline const char* name(Phase p) {
    switch (p) {
        case Phase::baseline: return "Referenz | A+B Hinten";
        case Phase::diverted: return "Getrennt | A S/PDIF, B Hinten";
        case Phase::filtered: return "EQ | A S/PDIF, EQ(A)+B Hinten";
        case Phase::restored: return "Rueckkehr | A+B Hinten";
    }
    return "?";
}
struct Result { Reading proc, digital, rear; };

inline void evaluate(Phase p, const Result& now, const Result& ref, unsigned digitalRate) {
    require(now.proc.complete() && now.digital.complete() && now.rear.complete()
          && ref.rear.complete() && ref.proc.complete() && ref.digital.complete(),"Messfenster fehlen");
    bool moved=(p==Phase::diverted || p==Phase::filtered);
    for (int c=0;c<channels;++c) {
        const auto& a=now.proc.ch[c];
        const auto& d=now.digital.ch[c];
        const auto& r=now.rear.ch[c];
        const auto& base=ref.rear.ch[c];
        if (p==Phase::baseline) {
            for (const auto& bin:base.level)
                require(bin.within(-60.,1.),"Referenz Hinten unplausibel");
        }
        require(a.level[witness].hi<=-100,"B im Prozess A");
        require(d.level[witness].hi<=-100,"B am Digitalausgang");
        require(r.level[witness].within(base.level[witness].mean(),.35),"Pegel B veraendert");
        for (int k=0;k<witness;++k) {
            require(a.level[k].within(-60.,.75),"A im Prozess fehlt oder veraendert");
            if (moved) require(d.level[k].within(-60.,1.),"A auf S/PDIF fehlt oder veraendert");
            else require(d.level[k].hi<=-100,"A unerwartet auf S/PDIF");
            if (p==Phase::diverted || (p==Phase::filtered && k==pilot)) {
                require(r.level[k].hi<=base.level[k].mean()-40.,"Originalton Hinten nachweisbar");
            } else {
                double gain=p==Phase::filtered ? expected(digitalRate,k):0.;
                require(r.level[k].within(base.level[k].mean()+gain,.5),"Falscher Frequenzgang Hinten");
            }
        }
        require(a.residual.hi<=-92 && d.residual.hi<=-92 && r.residual.hi<=-92,
                "Fremdanteil ausserhalb der Prueffrequenzen");
        if (!moved) require(d.peak<=.00001,"Digitalausgang nicht ruhig");
    }
}
} // namespace lab
