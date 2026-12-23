// Node voltages of a circuit by Newton's method; capacitors by the implicit Euler step.
// Node 0 is the reference. Every current is positive from the first terminal to the second.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

struct DiodeModel {
    double is, n, rs;           // saturation current, ideality, series resistance
    double gap = 1.11, xti = 3; // temperature law: silicon; 0.69 and 2 for Schottky
};
inline constexpr DiodeModel model_1n4148{2.52e-9, 1.752, 0.57};
inline constexpr DiodeModel model_1n5819{3.2e-7, 1.0, 0.06, 0.69, 2};
inline constexpr DiodeModel model_1n5822{3.0e-6, 1.1, 0.03, 0.69, 2};
inline constexpr DiodeModel model_clamp{1e-14, 1.05, 10}; // protection diode inside a chip

class Circuit {
public:
    double celsius = 25;
    std::vector<double> v; // node voltages, also the first guess of the next solution

    void begin(size_t nodes) {
        v.resize(nodes, 0.0);
        items_.clear();
    }
    int resistor(int a, int b, double ohm) { return add(Resistor, a, b, 0, 1 / ohm); }
    // `charge` is the voltage of the capacitor before this step.
    int capacitor(int a, int b, double farad, double esr, double charge, double dt) {
        return add(Capacitor, a, b, 0, 1 / (esr + dt / farad), charge);
    }
    int diode(int a, int k, const DiodeModel& m) {
        const int item = add(Diode, a, k, 0, 0);
        items_.back().model = m;
        return item;
    }
    int npn(int c, int b, int e) { return add(Npn, c, e, b, 0); }
    // Current flows from minus to plus inside a source, never backwards, never above the limit.
    int source(int minus, int plus, double volt, double ohm, double limit) {
        return add(Source, minus, plus, 0, 1 / ohm, volt, limit);
    }
    int regulator(int in, int out, int ground, double volt, double drop, double ohm, double limit) {
        return add(Regulator, in, out, ground, 1 / ohm, volt, limit, drop);
    }
    int load(int a, int b, double amp) { return add(Load, a, b, 0, amp); }
    int inject(int a, int b, double amp) { return add(Inject, a, b, 0, amp); }

    double current(int item) const { return items_[static_cast<size_t>(item)].i; }
    double base_current(int item) const { return items_[static_cast<size_t>(item)].ib; }

    // The same circuit for ngspice, see spice_check.py.
    std::string spice() const {
        std::string out;
        char text[400];
        const auto say = [&](const char* format, auto... x) {
            std::snprintf(text, sizeof(text), format, x...);
            out += text;
        };
        for (size_t k = 1; k < v.size(); ++k) say("rleak%zu %zu 0 1e9\n", k, k);
        for (size_t k = 0; k < items_.size(); ++k) {
            const Item& t = items_[k];
            const int a = t.a, b = t.b, c = t.c;
            switch (t.type) {
            case Resistor: say("r%zu %d %d %.9g\n", k, a, b, 1 / t.p); break;
            case Capacitor: say("b%zu %d %d i=(v(%d)-v(%d)-(%.12g))*%.12g\n", k, a, b, a, b, t.q, t.p); break;
            case Diode:
                say("d%zu %d %d dm%zu\n.model dm%zu d(is=%g n=%g rs=%g eg=%g xti=%g tnom=25)\n", k, a, b, k, k, t.model.is,
                    t.model.n, t.model.rs, t.model.gap, t.model.xti);
                break;
            case Npn: say("q%zu %d %d %d bc337\n", k, a, c, b); break;
            case Source: say("b%zu %d %d i=min(max((%.9g+v(%d)-v(%d))*%.9g,0),%.9g)\n", k, a, b, t.q, a, b, t.p, t.r); break;
            case Regulator:
                say("b%zu %d %d i=min(max((min(%.9g+v(%d),v(%d)-%.9g)-v(%d))*%.9g,0),%.9g)\n", k, a, b, t.q, c, a, t.s, b, t.p, t.r);
                break;
            case Load: say("b%zu %d %d i=%.9g*min(max(v(%d)-v(%d),0),1)\n", k, a, b, t.p, a, b); break;
            case Inject: say("i%zu %d %d %.9g\n", k, a, b, t.p); break;
            }
        }
        return out + ".model bc337 npn(is=5e-14 bf=300 br=10 xti=0 eg=0 tnom=25)\n.temp " + std::to_string(celsius) + "\n";
    }

    bool solve() {
        const size_t n = v.size() - 1, width = n + 1;
        for (int round = 0; round < 400; ++round) {
            m_.assign(n * width, 0.0);
            for (size_t k = 0; k < n; ++k) m_[k * width + k] = 1e-9; // leakage of a real board
            bool switched = false;
            for (auto& item : items_) {
                if (round) switched = choose_mode(item) || switched;
                stamp(item);
            }
            if (!eliminate(n)) return false;
            double change = 0;
            for (size_t k = 0; k < n; ++k) change = std::max(change, std::abs(m_[k * width + n] - v[k + 1]));
            // Short steps: a load without its supply would otherwise jump to thousands of volts.
            const double most = round < 40 ? 2 : round < 100 ? 0.5 : 0.1;
            for (size_t k = 0; k < n; ++k) v[k + 1] += std::clamp(m_[k * width + n] - v[k + 1], -most, most);
            if (change < 1e-5 && !switched && round) {
                m_.assign(n * width, 0.0);
                for (auto& item : items_) stamp(item); // currents at the final voltages
                return true;
            }
        }
        return false;
    }

private:
    enum Type { Resistor, Capacitor, Diode, Npn, Source, Regulator, Load, Inject };
    enum Mode { Normal, Dropout, Limit, Off };
    struct Item {
        Type type;
        int a, b, c;
        double p, q, r, s;
        DiodeModel model{};
        double i = 0, ib = 0;
        int mode = 0;
    };
    struct Slope {
        int node;
        double g;
    };

    int add(Type type, int a, int b, int c, double p, double q = 0, double r = 0, double s = 0) {
        items_.push_back({type, a, b, c, p, q, r, s, {}, 0, 0, 0});
        return static_cast<int>(items_.size()) - 1;
    }
    double at(int node) const { return v[static_cast<size_t>(node)]; }

    // Current i from node a to node b that depends on the voltages of `slopes`.
    void flow(int a, int b, double i, std::initializer_list<Slope> slopes) {
        const size_t width = v.size();
        double rest = -i;
        for (const auto& s : slopes) rest += s.g * at(s.node);
        const std::pair<int, double> ends[] = {{a, 1.0}, {b, -1.0}};
        for (const auto& [row, sign] : ends) {
            if (row == 0) continue;
            double* line = &m_[static_cast<size_t>(row - 1) * width];
            for (const auto& s : slopes) {
                if (s.node) line[s.node - 1] += sign * s.g;
            }
            line[width - 1] += sign * rest;
        }
    }

    // Exponent that continues as a straight line, so a bad guess cannot overflow.
    static std::pair<double, double> grow(double u, double vt) {
        constexpr double top = 0.9;
        const double e = std::exp(std::min(u, top) / vt);
        return {u <= top ? e : e * (1 + (u - top) / vt), e / vt};
    }

    void stamp(Item& t) {
        const double u = at(t.a) - at(t.b), kelvin = celsius + 273.15, vt = 8.617e-5 * kelvin;
        switch (t.type) {
        case Resistor:
        case Capacitor:
            t.i = (u - t.q) * t.p;
            flow(t.a, t.b, t.i, {{t.a, t.p}, {t.b, -t.p}});
            break;
        case Diode: {
            const double nvt = t.model.n * vt, warm = kelvin / 298.15;
            const double is = t.model.is * std::pow(warm, t.model.xti / t.model.n) *
                              std::exp((warm - 1) * t.model.gap / nvt);
            double x = u; // voltage of the junction without the series resistance
            if (u > 0) {
                x = std::min(u, nvt * std::log(u / (t.model.rs * is) + 1));
                for (int k = 0; k < 50; ++k) {
                    const double e = is * std::exp(x / nvt);
                    const double step = (x + t.model.rs * (e - is) - u) / (1 + t.model.rs * e / nvt);
                    x -= step;
                    if (std::abs(step) < 1e-12) break;
                }
            }
            const double e = is * std::exp(x / nvt);
            t.i = e - is;
            const double g = e < 1e-30 ? 0 : 1 / (nvt / e + t.model.rs);
            flow(t.a, t.b, t.i, {{t.a, g}, {t.b, -g}});
            break;
        }
        case Npn: { // a: collector, b: emitter, c: base; BC337-40
            constexpr double is = 5e-14, forward = 300, reverse = 10;
            const auto [e, ge] = grow(at(t.c) - at(t.b), vt);
            const auto [c, gc] = grow(at(t.c) - at(t.a), vt);
            const double to_emitter = is / forward * (e - 1), to_collector = is / reverse * (c - 1);
            const double through = is * (e - c);
            t.i = through - to_collector;
            t.ib = to_emitter + to_collector;
            flow(t.a, t.b, through, {{t.c, is * (ge - gc)}, {t.b, -is * ge}, {t.a, is * gc}});
            flow(t.c, t.b, to_emitter, {{t.c, is / forward * ge}, {t.b, -is / forward * ge}});
            flow(t.c, t.a, to_collector, {{t.c, is / reverse * gc}, {t.a, -is / reverse * gc}});
            break;
        }
        case Source: // from a (minus) to b (plus)
            t.i = t.mode == Limit ? t.r : t.mode == Off ? 0 : (t.q + u) * t.p;
            if (t.mode == Normal) flow(t.a, t.b, t.i, {{t.a, t.p}, {t.b, -t.p}});
            else flow(t.a, t.b, t.i, {});
            break;
        case Regulator: // a: input, b: output, c: ground
            t.i = t.mode == Limit ? t.r : t.mode == Off ? 0 : ((t.mode == Dropout ? at(t.a) - t.s : t.q + at(t.c)) - at(t.b)) * t.p;
            if (t.mode == Normal || t.mode == Dropout) flow(t.a, t.b, t.i, {{t.mode == Dropout ? t.a : t.c, t.p}, {t.b, -t.p}});
            else flow(t.a, t.b, t.i, {});
            break;
        case Inject:
            t.i = t.p;
            flow(t.a, t.b, t.i, {});
            break;
        case Load: // a constant current that needs one volt, a resistor below it
            t.i = t.mode == Limit ? t.p : t.mode == Off ? 0 : t.p * u;
            if (t.mode == Normal) flow(t.a, t.b, t.i, {{t.a, t.p}, {t.b, -t.p}});
            else flow(t.a, t.b, t.i, {});
            break;
        }
    }

    // Parts with a limit are straight lines; which one applies is decided by the last solution.
    // A limit is entered and left only through the working line, otherwise two limits chase each other.
    bool choose_mode(Item& t) const {
        double i, most = t.r;
        int line = Normal;
        const double u = at(t.a) - at(t.b);
        if (t.type == Load) {
            i = t.p * u;
            most = t.p;
        } else if (t.type == Source) {
            i = (t.q + u) * t.p;
        } else if (t.type == Regulator) {
            const double wanted = t.q + at(t.c), possible = at(t.a) - t.s;
            i = (std::min(wanted, possible) - at(t.b)) * t.p;
            if (possible < wanted) line = Dropout;
        } else {
            return false;
        }
        int mode = line;
        if (t.mode == Limit ? i >= most : t.mode == Off ? i <= 0 : false) mode = t.mode;
        else if (t.mode == line) mode = i > most ? Limit : i < 0 ? Off : line;
        return std::exchange(t.mode, mode) != mode;
    }

    bool eliminate(size_t n) {
        const size_t width = n + 1;
        for (size_t k = 0; k < n; ++k) {
            size_t best = k;
            for (size_t r = k + 1; r < n; ++r) {
                if (std::abs(m_[r * width + k]) > std::abs(m_[best * width + k])) best = r;
            }
            if (std::abs(m_[best * width + k]) < 1e-18) return false;
            if (best != k) {
                for (size_t c = 0; c < width; ++c) std::swap(m_[k * width + c], m_[best * width + c]);
            }
            for (size_t r = k + 1; r < n; ++r) {
                const double f = m_[r * width + k] / m_[k * width + k];
                if (f == 0) continue;
                for (size_t c = k; c < width; ++c) m_[r * width + c] -= f * m_[k * width + c];
            }
        }
        for (size_t k = n; k-- > 0;) {
            double sum = m_[k * width + n];
            for (size_t c = k + 1; c < n; ++c) sum -= m_[k * width + c] * m_[c * width + n];
            m_[k * width + n] = sum / m_[k * width + k];
        }
        return true;
    }

    std::vector<Item> items_;
    std::vector<double> m_;
};
