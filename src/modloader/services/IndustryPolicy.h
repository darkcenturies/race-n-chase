#pragma once
#include "ModData.h"
#include <cstdint>
#include <set>

namespace gta2k {
struct IndustryPolicy {
    struct { float range, halo, core, contact, strike, fade, jitter, cap; } arcGeometry{};
    struct { uint32_t period, first, ground, second, last, end, refresh, cooldown, shade, flicker; } arcTime{};
    struct { float damage, middle, below, above, lift, proximity; } arcHit{};
    struct { float range, x, step, y, z, width, band, lift, strikeSize, sparkSize; } arcBranch{};
    struct { uint8_t r, g, b, a, flat; } arcHalo{};
    struct { uint8_t r, g, b, a; } arcFork{};
    struct { uint8_t r, g, b, a; } arcBand{};
    struct { uint8_t r, g, b, a; } arcCore{};
    struct { uint8_t r, g, b, a; } arcEnd{};
    struct { float distance, radius, red, green, blue; } arcLight{};
    struct { float distance, dx, dy, dz, size; } arcSpark{};
    struct { uint8_t r, g, b, a; } arcSparkColor{};
    struct { uint32_t lights, sparks, life, delay; } arcBudget{};
    struct { float distance, offset, size, radius, red, green, blue, alarmRange; } beacon{};
    struct { uint8_t r, g, b, a; } beaconColor{};
    struct { uint32_t period, on, alarmPeriod, alarmOn; } beaconTime{};
    struct { float range, nearRange, activeRange, frequency, variation, horizontal, phase, vertical, overtone, harmonic, bend, bass, treble, second, minimum; } pipe{};
    struct { float range, fade, turn, wind, windX, windY, sweep, sweepY, riseFall, fadeTail, drift, load, puff, rotation; } plume{};
    struct { uint32_t limit, towerPuffs, towerDelay, towerJitter, stackDelay, stackJitter; } plumeBudget{};
    struct { float life, lifePuff, rise, risePuff, size, sizePuff, opacity, opacityPuff, birth, spread, start, growth, alpha, initial; } tower{};
    struct { float life, lifePuff, rise, risePuff, size, sizePuff, opacity, opacityPuff, birth, spread, start, growth, alpha, initial, lifeLoad, riseLoad, opacityLoad; } stack{};
    struct { uint8_t r, g, b, a; } towerColor{};
    struct { uint8_t r, g, b, a; } stackColor{};
    struct { float radius, inner, spread, stackRadius, lift; } plumeSource{};
    struct { float duration, relief, strength, sway, drift, rise, size, growth, alpha, birth, range, initial, draw; } vent{};
    struct { uint32_t period, offset, jitter, release, reliefDelay, ventDelay, ventJitter, life; } ventTime{};
    struct { uint8_t r, g, b, a; } ventColor{};
    struct { float arc, pump, vent, relief; } audioRange{};
    struct { float arc, flash, pump, vent, relief; } audioGain{};
    struct { float fundamental, first, second, fourth, eighth, variation, rate; } audioHum{};
    struct { float fundamental, first, second, fourth, noise, variation, rate; } audioPump{};
    struct { float smoothing, attack, release, variation, rate, high, low; } audioHiss{};
    struct { float nearSpawn, farSpawn, request, retire, shift, vehicle, arrive; } population{};
    struct { uint32_t tick, initial, rest, retry; } populationTime{};
    bool valid=false;
};
namespace industry {
inline bool Field(const std::string& text,float& value) {
    return ModData::Number(text,value) && value>=.00001f && value<=4096.f;
}
inline bool Field(const std::string& text,uint32_t& value) {
    return ModData::Parse(text,value) && value && value<=600000u;
}
inline bool Field(const std::string& text,uint8_t& value) {
    return ModData::Parse(text,value);
}
template<typename... T> inline bool Fields(const std::vector<std::string>& row,T&... fields) {
    size_t i=2;
    return row.size()==2+sizeof...(fields) && (Field(row[i++],fields) && ...);
}
}
inline const IndustryPolicy& IndustrySettings() {
    static const auto tuning=[] {
        using industry::Fields;
        IndustryPolicy v;
        std::set<std::string> seen;
        for(const auto& row:ModData::Rows("world")) {
            if(row.size()<2 || row[0]!="industry")continue;
            bool ok=false;
            if (row[1]=="arc-geometry") ok=Fields(row, v.arcGeometry.range, v.arcGeometry.halo, v.arcGeometry.core, v.arcGeometry.contact, v.arcGeometry.strike, v.arcGeometry.fade, v.arcGeometry.jitter, v.arcGeometry.cap);
            else if (row[1]=="arc-time") ok=Fields(row, v.arcTime.period, v.arcTime.first, v.arcTime.ground, v.arcTime.second, v.arcTime.last, v.arcTime.end, v.arcTime.refresh, v.arcTime.cooldown, v.arcTime.shade, v.arcTime.flicker);
            else if (row[1]=="arc-hit") ok=Fields(row, v.arcHit.damage, v.arcHit.middle, v.arcHit.below, v.arcHit.above, v.arcHit.lift, v.arcHit.proximity);
            else if (row[1]=="arc-branch") ok=Fields(row, v.arcBranch.range, v.arcBranch.x, v.arcBranch.step, v.arcBranch.y, v.arcBranch.z, v.arcBranch.width, v.arcBranch.band, v.arcBranch.lift, v.arcBranch.strikeSize, v.arcBranch.sparkSize);
            else if (row[1]=="arc-halo") ok=Fields(row, v.arcHalo.r, v.arcHalo.g, v.arcHalo.b, v.arcHalo.a, v.arcHalo.flat);
            else if (row[1]=="arc-fork") ok=Fields(row, v.arcFork.r, v.arcFork.g, v.arcFork.b, v.arcFork.a);
            else if (row[1]=="arc-band") ok=Fields(row, v.arcBand.r, v.arcBand.g, v.arcBand.b, v.arcBand.a);
            else if (row[1]=="arc-core") ok=Fields(row, v.arcCore.r, v.arcCore.g, v.arcCore.b, v.arcCore.a);
            else if (row[1]=="arc-end") ok=Fields(row, v.arcEnd.r, v.arcEnd.g, v.arcEnd.b, v.arcEnd.a);
            else if (row[1]=="arc-light") ok=Fields(row, v.arcLight.distance, v.arcLight.radius, v.arcLight.red, v.arcLight.green, v.arcLight.blue);
            else if (row[1]=="arc-spark") ok=Fields(row, v.arcSpark.distance, v.arcSpark.dx, v.arcSpark.dy, v.arcSpark.dz, v.arcSpark.size);
            else if (row[1]=="arc-spark-color") ok=Fields(row, v.arcSparkColor.r, v.arcSparkColor.g, v.arcSparkColor.b, v.arcSparkColor.a);
            else if (row[1]=="arc-budget") ok=Fields(row, v.arcBudget.lights, v.arcBudget.sparks, v.arcBudget.life, v.arcBudget.delay);
            else if (row[1]=="beacon") ok=Fields(row, v.beacon.distance, v.beacon.offset, v.beacon.size, v.beacon.radius, v.beacon.red, v.beacon.green, v.beacon.blue, v.beacon.alarmRange);
            else if (row[1]=="beacon-color") ok=Fields(row, v.beaconColor.r, v.beaconColor.g, v.beaconColor.b, v.beaconColor.a);
            else if (row[1]=="beacon-time") ok=Fields(row, v.beaconTime.period, v.beaconTime.on, v.beaconTime.alarmPeriod, v.beaconTime.alarmOn);
            else if (row[1]=="pipe") ok=Fields(row, v.pipe.range, v.pipe.nearRange, v.pipe.activeRange, v.pipe.frequency, v.pipe.variation, v.pipe.horizontal, v.pipe.phase, v.pipe.vertical, v.pipe.overtone, v.pipe.harmonic, v.pipe.bend, v.pipe.bass, v.pipe.treble, v.pipe.second, v.pipe.minimum);
            else if (row[1]=="plume") ok=Fields(row, v.plume.range, v.plume.fade, v.plume.turn, v.plume.wind, v.plume.windX, v.plume.windY, v.plume.sweep, v.plume.sweepY, v.plume.riseFall, v.plume.fadeTail, v.plume.drift, v.plume.load, v.plume.puff, v.plume.rotation);
            else if (row[1]=="plume-budget") ok=Fields(row, v.plumeBudget.limit, v.plumeBudget.towerPuffs, v.plumeBudget.towerDelay, v.plumeBudget.towerJitter, v.plumeBudget.stackDelay, v.plumeBudget.stackJitter);
            else if (row[1]=="tower") ok=Fields(row, v.tower.life, v.tower.lifePuff, v.tower.rise, v.tower.risePuff, v.tower.size, v.tower.sizePuff, v.tower.opacity, v.tower.opacityPuff, v.tower.birth, v.tower.spread, v.tower.start, v.tower.growth, v.tower.alpha, v.tower.initial);
            else if (row[1]=="stack") ok=Fields(row, v.stack.life, v.stack.lifePuff, v.stack.rise, v.stack.risePuff, v.stack.size, v.stack.sizePuff, v.stack.opacity, v.stack.opacityPuff, v.stack.birth, v.stack.spread, v.stack.start, v.stack.growth, v.stack.alpha, v.stack.initial, v.stack.lifeLoad, v.stack.riseLoad, v.stack.opacityLoad);
            else if (row[1]=="tower-color") ok=Fields(row, v.towerColor.r, v.towerColor.g, v.towerColor.b, v.towerColor.a);
            else if (row[1]=="stack-color") ok=Fields(row, v.stackColor.r, v.stackColor.g, v.stackColor.b, v.stackColor.a);
            else if (row[1]=="plume-source") ok=Fields(row, v.plumeSource.radius, v.plumeSource.inner, v.plumeSource.spread, v.plumeSource.stackRadius, v.plumeSource.lift);
            else if (row[1]=="vent") ok=Fields(row, v.vent.duration, v.vent.relief, v.vent.strength, v.vent.sway, v.vent.drift, v.vent.rise, v.vent.size, v.vent.growth, v.vent.alpha, v.vent.birth, v.vent.range, v.vent.initial, v.vent.draw);
            else if (row[1]=="vent-time") ok=Fields(row, v.ventTime.period, v.ventTime.offset, v.ventTime.jitter, v.ventTime.release, v.ventTime.reliefDelay, v.ventTime.ventDelay, v.ventTime.ventJitter, v.ventTime.life);
            else if (row[1]=="vent-color") ok=Fields(row, v.ventColor.r, v.ventColor.g, v.ventColor.b, v.ventColor.a);
            else if (row[1]=="audio-range") ok=Fields(row, v.audioRange.arc, v.audioRange.pump, v.audioRange.vent, v.audioRange.relief);
            else if (row[1]=="audio-gain") ok=Fields(row, v.audioGain.arc, v.audioGain.flash, v.audioGain.pump, v.audioGain.vent, v.audioGain.relief);
            else if (row[1]=="audio-hum") ok=Fields(row, v.audioHum.fundamental, v.audioHum.first, v.audioHum.second, v.audioHum.fourth, v.audioHum.eighth, v.audioHum.variation, v.audioHum.rate);
            else if (row[1]=="audio-pump") ok=Fields(row, v.audioPump.fundamental, v.audioPump.first, v.audioPump.second, v.audioPump.fourth, v.audioPump.noise, v.audioPump.variation, v.audioPump.rate);
            else if (row[1]=="audio-hiss") ok=Fields(row, v.audioHiss.smoothing, v.audioHiss.attack, v.audioHiss.release, v.audioHiss.variation, v.audioHiss.rate, v.audioHiss.high, v.audioHiss.low);
            else if (row[1]=="population") ok=Fields(row, v.population.nearSpawn, v.population.farSpawn, v.population.request, v.population.retire, v.population.shift, v.population.vehicle, v.population.arrive);
            else if (row[1]=="population-time") ok=Fields(row, v.populationTime.tick, v.populationTime.initial, v.populationTime.rest, v.populationTime.retry);
            else continue;
            if(!ok || !seen.insert(row[1]).second)return IndustryPolicy{};
        }
        const auto& a=v.arcTime;
        const auto& b=v.beaconTime;
        const auto& t=v.ventTime;
        const auto& p=v.population;
        const bool valid=seen.size()==34 &&
            a.first<a.ground && a.ground<a.second && a.second<a.last && a.last<a.end && a.end<a.period &&
            b.on<=b.period && b.alarmOn<=b.alarmPeriod && t.offset+t.jitter+t.release<=t.period &&
            p.nearSpawn<p.farSpawn && p.farSpawn<=p.request && p.request<p.retire &&
            v.arcHit.middle<=1.f && v.arcBudget.lights<=32 && v.arcBudget.sparks<=64 &&
            v.plumeBudget.limit<=2048 && v.plumeBudget.towerPuffs<=32 &&
            v.audioHiss.smoothing<=1.f && v.vent.alpha<=255 && v.tower.life+v.tower.lifePuff<120 &&
            v.stack.life+v.stack.lifePuff+v.stack.lifeLoad<120 &&
            v.pipe.horizontal<=1 && v.pipe.vertical<=1 && v.pipe.overtone<=1 && v.pipe.bend<=1;
        if(!valid)return IndustryPolicy{};
        v.valid=true;
        return v;
    }();
    return tuning;
}
}
