#pragma once
// The filter owns the file format. Mod Loader supplies an ordinary data replacement.
struct ColourPreset {
    float day[4]{}, night[4]{};

    bool load() {
        wchar_t path[MAX_PATH]{};
        const auto n = GetFullPathNameW(L"data\\colourfilter.dat", MAX_PATH, path, nullptr);
        if (!n || n >= MAX_PATH || GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) return false;
        const wchar_t* keys[] = {L"DayContrast", L"DaySaturation", L"DayCool", L"DayLift",
                                  L"NightContrast", L"NightSaturation", L"NightCool", L"NightLift"};
        const int low[] = {50, 0, -30, -20}, high[] = {150, 150, 30, 20};
        for (int i = 0; i < 8; ++i) {
            const int v = int(GetPrivateProfileIntW(L"ColorFilter", keys[i], 999, path));
            if (v < low[i % 4] || v > high[i % 4]) return false;
            (i < 4 ? day : night)[i % 4] = v * .01f;
        }
        return true;
    }

    void evaluate(float hour, float* output) const {
        // Dawn from 04:00 to 07:00 and dusk from 18:00 to 21:00.
        float t = hour < 12.f ? (7.f - hour) / 3.f : (hour - 18.f) / 3.f;
        t = t < 0.f ? 0.f : t > 1.f ? 1.f : t;
        t = t*t*(3.f - 2.f*t);
        for (int i = 0; i < 4; ++i) output[i] = day[i] + t*(night[i]-day[i]);
    }
};
