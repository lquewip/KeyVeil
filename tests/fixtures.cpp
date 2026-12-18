// SPDX-License-Identifier: MIT
#include "../engine/KeyVeil.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <random>
#include <stdexcept>
#include <vector>
#include <string>

using Signal = std::vector<float>;
constexpr unsigned rate = 48000;

Signal load(const std::string& id) {
    std::ifstream f(id + ".pcm", std::ios::binary | std::ios::ate);
    const std::streamoff bytes = f.tellg();
    if (bytes < rate * 4 || bytes % 4) throw std::runtime_error(id + " invalid PCM");
    Signal x(bytes / 4);
    f.seekg(0);
    if (!f.read(reinterpret_cast<char*>(x.data()), bytes))
        throw std::runtime_error(id + " read error");
    return x;
}

double power(const Signal& x) {
    double sum = 0;
    for (double v : x) sum += v * v;
    return sum / x.size();
}

void measure(const std::string& id, const Signal& x) {
    if (8 * rate > x.size()) throw std::runtime_error("short calibration track");
    keyveil::Calibrator calibration(rate);
    const float* in = x.data();
    calibration.process(&in, 1, 8 * rate);
    keyveil::Processor p(rate, 20261218);
    Signal y = x;
    const unsigned delay = p.latencyFrames();
    y.resize(x.size() + delay);
    for (size_t i = 0; i < y.size(); i += 480) {
        float* ptr = y.data() + i;
        p.process(&ptr, 1, static_cast<unsigned>(std::min<size_t>(480, y.size()-i)), {});
    }
    double diff = 0;
    for (size_t i = 0; i < x.size(); ++i) {
        double d = y[i + delay] - x[i];
        diff += d * d;
    }
    const double input = power(x);
    if (!(input > 0) || !std::isfinite(input) || !std::isfinite(diff))
        throw std::runtime_error(id + " invalid signal");
    const auto stats = p.metrics();
    const double seconds = static_cast<double>(x.size()) / rate;
    std::cout << id << ',' << seconds << ',' << 10*std::log10(input) << ',' << delay
              << ',' << stats.detections << ',' << stats.detections/seconds << ',' << stats.decoys
              << ',' << 10*std::log10(diff / x.size() / input)
              << ',' << calibration.count() << ',' << calibration.toneCode() << '\n';
}

// Same ten contacts per two seconds as engine_tests.cpp, repeated at fixed phase.
using Times = std::vector<size_t>;
Times makeContacts(Signal& keys) {
    constexpr double tau = 6.283185307179586;
    Times times;
    for (size_t base = 0; base < keys.size(); base += 2 * rate) {
        std::minstd_rand rng(12);
        for (int j = 0; j < 10; ++j) {
            times.push_back(base + size_t((.16 + .16217 * j) * rate));
            for (unsigned i = 0; i < rate / 30; ++i) {
                const double t = i / double(rate);
                const double click = (double(rng()) / rng.max() - .5) * 1.1 * std::exp(-640 * t);
                const double ring = std::sin(tau * (2120 + j * 265) * t) * std::exp(-205 * t);
                const double body = std::sin(tau * (710 + j * 40) * t) * std::exp(-155 * t);
                keys[times.back() + i] = float(click + .57 * ring + .50 * body);
            }
        }
    }
    return times;
}

struct Counts { size_t matched, extra; };
Counts score(Signal& samples, const Times& times) {
    keyveil::Processor p(rate, 20261218);
    samples.resize(samples.size() + p.latencyFrames());
    Times hits;
    constexpr unsigned block = rate / 1000;
    for (size_t i = 0; i < samples.size(); i += block) {
        float* ptr = samples.data() + i;
        const auto before = p.metrics().detections;
        p.process(&ptr, 1, unsigned(std::min<size_t>(block, samples.size() - i)), {});
        if (p.metrics().detections > before) hits.push_back(i);
    }
    size_t matched = 0;
    for (const auto start : times) {
        const auto hit = std::lower_bound(hits.begin(), hits.end(), start);
        if (hit != hits.end() && *hit < start + rate / 150) ++matched;
    }
    return {matched, size_t(p.metrics().detections) - matched};
}

void controlled(std::ostream& out, const std::string& id, int db) {
    Signal voice = load(id);
    voice.resize(voice.size() / (2 * rate) * (2 * rate));
    Signal keys(voice.size()), combo(voice.size());
    const auto times = makeContacts(keys);
    const float gain = float(std::sqrt(std::pow(10., db / 10.) * power(voice) / power(keys)));
    float peak = 1;
    for (size_t i = 0; i < keys.size(); ++i) {
        keys[i] *= gain;
        combo[i] = voice[i] + keys[i];
        peak = std::max(peak, std::abs(combo[i]));
    }
    out << id << ',' << db << ',' << times.size();
    for (auto track : {&combo, &keys, &voice}) {
        for (auto& v : *track) v /= peak;
        const auto counts = score(*track, times);
        out << ',' << counts.matched << ',' << counts.extra;
    }
    out << '\n';
}

int main() try {
    std::cout << std::fixed << std::setprecision(3)
              << "id,seconds,input_rms_dbfs,delay_frames,detections,per_second,decoys,difference_db,cal_count,cal_code\n";
    for (auto id : {"Modelm","Laptop_keyboard","Keyboard_noise","Computer_keyboard","Alice_Arnold_voice","Tony_Robinson_voice","fan"})
        measure(id, load(id));
    auto mix = load("Alice_Arnold_voice");
    auto keys = load("Modelm");
    if (keys.size() < mix.size()) throw std::runtime_error("short keyboard track");
    keys.resize(mix.size());
    const float gain = static_cast<float>(std::sqrt(0.1 * power(mix) / power(keys)));
    float peak = 1;
    for (size_t i = 0; i < mix.size(); ++i) {
        mix[i] += gain * keys[i];
        peak = std::max(peak, std::abs(mix[i]));
    }
    for (auto& v : mix) v /= peak;
    measure("voice_plus_Modelm", mix);
    std::ofstream out;
    out.exceptions(std::ios::failbit | std::ios::badbit);
    out.open("contacts.csv");
    out << "id,relative_db,contacts,mix_matched,mix_extra,keys_matched,keys_extra,voice_matched,voice_extra\n";
    for (auto id : {"Alice_Arnold_voice", "Tony_Robinson_voice"})
        for (int db : {-10, -15}) controlled(out, id, db);
    out.close();
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
