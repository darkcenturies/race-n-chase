#pragma once
#include <cstdint>
#include <algorithm>
#include <cstring>
#include <iterator>

namespace gta2k_pixel {
// Rectangles were measured on the active campaign texture images. The
// 128-unit coordinates refer to texture UVs, independent of source size.
struct PaneGrid {
    std::uint8_t x, y, stepX, stepY, width, height, columns, rows;
    std::uint8_t omittedRepeatV = 0; // one-based V repeat, zero keeps every repeat
};
struct FacadeLayout {
    const char* texture;
    std::uint16_t width, height;
    std::uint8_t warmPercent;
    PaneGrid groups[3];
    int replacementModel = -1;
    int casinoModel = -1, casinoLodModel = -1;
    std::uint8_t horizontalRoomPeriod = 0;
    bool foreverOnly = false;
};
inline constexpr FacadeLayout FacadeLayouts[] = {
    // Keep case-insensitive name order for FindFacadeTile. Only the Forever
    // profile may use the additional glass and classic PC size variants.
    {"1stfloor4_256", 128, 128, 86, {{17, 27, 37, 0, 19, 78, 3, 1}}, -1, -1, -1, 0, true},
    {"1stfloor4_256128", 128, 128, 86, {{17, 27, 37, 0, 19, 78, 3, 1}}, -1, -1, -1, 0, true},
    {"1stfloor5_256high128", 128, 128, 86, {{31, 19, 43, 0, 29, 21, 2, 1}}, -1, -1, -1, 0, true},
    {"1stfloor7_256128", 128, 128, 86, {{14, 37, 37, 0, 25, 35, 3, 1}}, -1, -1, -1, 0, true},
    {"1stfloor9b_256128", 128, 128, 86, {{25, 31, 58, 0, 23, 60, 2, 1}}, -1, -1, -1, 0, true},
    {"1stfloor_11_256", 128, 128, 86, {{14, 25, 0, 0, 17, 37, 1, 1}, {72, 25, 0, 0, 35, 37, 1, 1}}, -1, -1, -1, 0, true},
    {"1stfloor_11dr_128", 128, 128, 86, {{17, 31, 0, 0, 21, 60, 1, 1}}, -1, -1, -1, 0, true},
    {"1stfloor_11up_128", 128, 128, 86, {{17, 31, 0, 0, 21, 60, 1, 1}, {74, 31, 0, 0, 33, 60, 1, 1}}, -1, -1, -1, 0, true},
    {"airportwindowsmall1", 128, 128, 86, {{19, 46, 0, 0, 89, 66, 1, 1}}, -1, -1, -1, 0, true},
    {"beigetenbot256128", 128, 128, 86, {{8, 31, 43, 0, 25, 23, 3, 1}}, -1, -1, -1, 0, true},
    {"bigwindow", 128, 128, 86, {{40, 11, 0, 0, 47, 42, 1, 1}, {8, 11, 98, 0, 14, 98, 2, 1}}, -1, -1, -1, 0, true},
    {"blackofficewhitestrip", 64, 64, 86, {{4, 10, 0, 64, 56, 43, 1, 2}}, -1, -1, -1, 0, true},
    // The Staunton block wraps U by three repeats partway through a window.
    // The first window row is cropped at the top of its lowest UV repeat.
    {"bluewin256", 128, 128, 76, {{22, 18, 36, 0, 19, 22, 3, 1, 2},
                                {22, 57, 36, 0, 19, 25, 3, 1},
                                {22, 97, 36, 0, 19, 28, 3, 1}}, -1, -1, -1, 3},
    {"browntenbtm256128", 128, 128, 86, {{8, 29, 0, 0, 37, 60, 1, 1}}, -1, -1, -1, 0, true},
    {"build14win", 64, 64, 86, {{20, 44, 64, 0, 25, 48, 2, 1}}, -1, -1, -1, 0, true},
    {"build15top", 64, 64, 86, {{45, 41, 0, 0, 37, 47, 1, 1}}, -1, -1, -1, 0, true},
    {"build18win", 128, 128, 86, {{13, 21, 38, 66, 25, 35, 3, 2}}, -1, -1, -1, 0, true},
    {"build23", 128, 128, 86, {{21, 56, 60, 0, 27, 56, 2, 1}}, -1, -1, -1, 0, true},
    {"build24", 128, 128, 86, {{27, 33, 56, 0, 25, 64, 2, 1}}, -1, -1, -1, 0, true},
    {"build25", 128, 128, 86, {{17, 33, 37, 56, 21, 27, 3, 2}}, -1, -1, -1, 0, true},
    {"build27", 128, 128, 86, {{19, 45, 62, 0, 27, 56, 2, 1}}, -1, -1, -1, 0, true},
    {"build28", 128, 128, 86, {{14, 52, 64, 0, 31, 56, 2, 1}}, -1, -1, -1, 0, true},
    {"build2top", 64, 64, 86, {{23, 23, 64, 0, 21, 66, 2, 1}}, -1, -1, -1, 0, true},
    {"build2win", 64, 64, 86, {{15, 20, 62, 0, 25, 77, 2, 1}}, -1, -1, -1, 0, true},
    {"build4win1", 64, 64, 86, {{26, 21, 20, 0, 15, 64, 3, 1}}, -1, -1, -1, 0, true},
    {"build5pillar", 64, 64, 86, {{52, 19, 0, 64, 25, 35, 1, 2}}, -1, -1, -1, 0, true},
    {"build5win", 64, 64, 86, {{18, 23, 65, 62, 26, 30, 2, 2}}, -1, -1, -1, 0, true},
    {"buildbot2_256", 128, 128, 86, {{17, 6, 60, 0, 37, 23, 2, 1}}, -1, -1, -1, 0, true},
    {"buildbot3_256128", 128, 128, 86, {{12, 23, 31, 68, 12, 35, 4, 2}}, -1, -1, -1, 0, true},
    {"buildbot_256", 128, 128, 86, {{14, 14, 23, 60, 10, 33, 5, 2}}, -1, -1, -1, 0, true},
    {"buildbot_256128", 128, 128, 86, {{14, 14, 23, 60, 10, 33, 5, 2}}, -1, -1, -1, 0, true},
    {"buildgrnd1_256", 128, 128, 86, {{21, 31, 31, 0, 14, 68, 3, 1}}, -1, -1, -1, 0, true},
    {"buildtop2_256", 128, 128, 86, {{17, 23, 66, 0, 35, 37, 2, 1}}, -1, -1, -1, 0, true},
    {"buildtop2_256128", 128, 128, 86, {{17, 23, 66, 0, 35, 37, 2, 1}}, -1, -1, -1, 0, true},
    {"buildtop_256", 128, 128, 86, {{14, 35, 31, 58, 12, 31, 4, 2}}, -1, -1, -1, 0, true},
    {"buildtop_256128", 128, 128, 86, {{14, 31, 23, 60, 10, 31, 5, 2}}, -1, -1, -1, 0, true},
    {"combluewindow128", 128, 128, 86, {{15, 24, 60, 57, 36, 29, 2, 2}}, -1, -1, -1, 0, true},
    {"compillrwind256", 128, 128, 86, {{25, 20, 25, 56, 15, 33, 3, 2}}, -1, -1, -1, 0, true},
    {"compillrwind256128", 128, 128, 86, {{25, 20, 25, 56, 15, 33, 3, 2}}, -1, -1, -1, 0, true},
    {"comsky128", 128, 128, 52, {{3, 14, 13, 40, 9, 17, 9, 3}}, 1442},
    {"comsky64", 64, 64, 52, {{3, 14, 13, 40, 9, 17, 9, 3}}, 1543},
    // The last lower-row repeat is clipped by the tower setback.
    {"darkersky256", 128, 128, 82, {{24, 27, 31, 0, 19, 17, 3, 1}, {24, 85, 31, 0, 17, 22, 3, 1, 5}}, 1461},
    {"darkersky64", 64, 64, 82, {{62, 31, 20, 28, 12, 11, 3, 4}}, 1501},
    {"dragwin4_128hv", 64, 64, 86, {{24, 23, 52, 0, 20, 62, 2, 1}}, -1, -1, -1, 0, true},
    {"greytenbase256128", 128, 128, 86, {{10, 72, 78, 0, 25, 43, 2, 1}}, -1, -1, -1, 0, true},
    {"greytendetwin256128", 128, 128, 86, {{12, 9, 45, 46, 13, 23, 3, 3}}, -1, -1, -1, 0, true},
    {"hilo4_1", 64, 64, 78, {{22, 7, 34, 65, 20, 31, 3, 2}}, 1515},
    {"hilo4_2", 64, 64, 78, {{19, 53, 36, 0, 22, 36, 3, 1}}, 1515},
    {"hilo4_3", 64, 64, 78, {{22, 29, 18, 60, 12, 27, 5, 2}}, 1515},
    {"hilo4_4", 64, 64, 78, {{8, 15, 42, 42, 30, 16, 3, 3}}, 1515},
    {"hotel_kb3_256128", 128, 128, 86, {{21, 52, 56, 0, 33, 60, 2, 1}}, -1, -1, -1, 0, true},
    {"hotelkb2b_128", 128, 128, 86, {{31, 29, 0, 0, 60, 41, 1, 1}}, -1, -1, -1, 0, true},
    {"ind_italywinda128", 128, 128, 86, {{23, 21, 63, 0, 20, 92, 2, 1}}, -1, -1, -1, 0, true},
    {"ind_tenred128", 64, 64, 95, {{26, 25, 57, 64, 18, 22, 2, 2}}},
    {"ind_tenred256128", 128, 128, 86, {{17, 12, 70, 66, 24, 33, 2, 2}}, -1, -1, -1, 0, true},
    {"ind_window", 128, 128, 86, {{38, 7, 0, 0, 51, 66, 1, 1}, {99, 7, 0, 39, 25, 29, 1, 2}}, -1, -1, -1, 0, true},
    {"indbuildhidec128", 128, 128, 86, {{10, 17, 43, 0, 31, 21, 2, 1}}, -1, -1, -1, 0, true},
    {"indmidbeigeten128", 128, 128, 86, {{19, 14, 69, 60, 20, 30, 2, 2}}, -1, -1, -1, 0, true},
    {"indmidbrwnten128", 128, 128, 86, {{19, 14, 69, 60, 20, 30, 2, 2}}, -1, -1, -1, 0, true},
    {"indnewbuilds01d", 64, 64, 86, {{10, 8, 33, 25, 10, 14, 4, 4}}, -1, -1, -1, 0, true},
    {"indredten128", 128, 128, 86, {{6, 27, 43, 0, 31, 87, 3, 1}}, -1, -1, -1, 0, true},
    {"indten2btm128", 128, 128, 86, {{16, 17, 61, 66, 27, 36, 2, 2}}, -1, -1, -1, 0, true},
    {"indten2top128", 128, 128, 86, {{16, 59, 61, 0, 27, 43, 2, 1}}, -1, -1, -1, 0, true},
    {"indtena128", 128, 128, 86, {{19, 21, 64, 60, 25, 33, 2, 2}}, -1, -1, -1, 0, true},
    {"indtenbtm128", 128, 128, 86, {{19, 21, 64, 62, 27, 33, 2, 2}}, -1, -1, -1, 0, true},
    {"indtendark128", 128, 128, 86, {{23, 14, 33, 66, 10, 31, 3, 2}}, -1, -1, -1, 0, true},
    {"indtendarkb128", 128, 128, 86, {{27, 14, 45, 66, 25, 31, 2, 2}}, -1, -1, -1, 0, true},
    {"indtentop128", 128, 128, 86, {{21, 64, 62, 0, 23, 50, 2, 1}}, -1, -1, -1, 0, true},
    {"inwindow1", 128, 128, 86, {{5, 5, 32, 0, 26, 116, 4, 1}}, -1, -1, -1, 0, true},
    {"inwindow1128", 128, 128, 86, {{5, 5, 32, 0, 26, 116, 4, 1}}, -1, -1, -1, 0, true},
    {"inwindow1shdw", 128, 128, 86, {{5, 5, 32, 0, 26, 116, 4, 1}}, -1, -1, -1, 0, true},
    {"inwindow4128", 128, 128, 86, {{7, 7, 32, 59, 24, 53, 4, 2}}, -1, -1, -1, 0, true},
    {"itenhoteltop", 64, 64, 86, {{23, 33, 33, 23, 17, 12, 3, 3}}, -1, -1, -1, 0, true},
    {"lodwindowkb1_64", 64, 64, 76, {{11, 20, 59, 0, 40, 86, 2, 1}}, 1536},
    {"low_win1", 128, 128, 86, {{6, 45, 52, 0, 32, 64, 2, 1}}, -1, -1, -1, 0, true},
    {"low_win2", 128, 128, 86, {{15, 53, 41, 0, 16, 54, 3, 1}}, -1, -1, -1, 0, true},
    {"low_win3", 128, 128, 86, {{11, 52, 41, 0, 18, 57, 3, 1}}, -1, -1, -1, 0, true},
    {"lower2_256", 128, 128, 82, {{24, 27, 31, 0, 19, 17, 3, 1}, {24, 85, 31, 0, 17, 22, 3, 1}}, 1446},
    {"lower_1-256128", 128, 128, 78, {{6, 34, 0, 0, 19, 26, 1, 1}, {30, 34, 36, 0, 31, 26, 2, 1}, {103, 34, 0, 0, 19, 26, 1, 1}}, 1456},
    {"newallktenb1128", 128, 128, 86, {{12, 8, 43, 45, 12, 27, 3, 3}}, -1, -1, -1, 0, true},
    {"newindow10128", 128, 128, 86, {{10, 45, 60, 0, 45, 70, 2, 1}}, -1, -1, -1, 0, true},
    {"newindow3-1", 64, 64, 86, {{8, 9, 31, 0, 20, 104, 4, 1}}, -1, -1, -1, 0, true},
    {"newindow5128", 128, 128, 86, {{10, 45, 60, 0, 45, 70, 2, 1}}, -1, -1, -1, 0, true},
    {"newindow7128", 128, 128, 86, {{10, 45, 60, 0, 45, 70, 2, 1}}, -1, -1, -1, 0, true},
    {"newindows4_128", 128, 128, 86, {{21, 13, 68, 64, 21, 34, 2, 2}}, -1, -1, -1, 0, true},
    {"newwin1b_64hv", 64, 64, 86, {{37, 46, 0, 0, 48, 65, 1, 1}}, -1, -1, -1, 0, true},
    {"newwin3_128hv", 128, 128, 86, {{38, 31, 0, 0, 53, 61, 1, 1}}, -1, -1, -1, 0, true},
    {"niceten256", 128, 128, 92, {{10, 15, 26, 65, 12, 30, 2, 2}, {77, 15, 25, 65, 14, 30, 2, 2}}},
    {"photowindow1128", 128, 128, 86, {{22, 29, 62, 0, 22, 74, 2, 1}}, -1, -1, -1, 0, true},
    {"pjwindb128", 128, 128, 86, {{19, 26, 0, 58, 34, 24, 1, 2}, {81, 26, 0, 58, 20, 24, 1, 2}}, -1, -1, -1, 0, true},
    {"redbuild128", 128, 128, 86, {{8, 17, 43, 60, 23, 39, 3, 2}}, -1, -1, -1, 0, true},
    {"sfwindow14_128", 128, 128, 86, {{17, 54, 62, 0, 31, 65, 2, 1}}, -1, -1, -1, 0, true},
    {"sky24_64hv", 64, 64, 86, {{4, 21, 0, 58, 120, 23, 1, 2}}, -1, -1, -1, 0, true},
    {"skybig256128", 128, 128, 64, {{3, 24, 18, 42, 14, 16, 7, 3}}, 1441},
    {"skyblueb128", 128, 128, 45, {{4, 7, 25, 31, 17, 20, 5, 4}}, 1441},
    {"skyblueblod", 64, 64, 45, {{4, 7, 25, 31, 17, 20, 5, 4}}, 1544},
    {"skyrbrown256128", 128, 128, 86, {{4, 6, 33, 27, 25, 19, 4, 4}}, -1, -1, -1, 0, true},
    {"skyrxx256", 128, 128, 86, {{14, 14, 58, 43, 43, 27, 2, 2}}, -1, -1, -1, 0, true},
    {"skyscrp26b_1", 64, 64, 82, {{62, 31, 20, 28, 12, 11, 3, 4}}, 1545},
    {"snipe_1", 64, 64, 78, {{6, 34, 0, 0, 19, 26, 1, 1}, {30, 34, 36, 0, 31, 26, 2, 1}, {103, 34, 0, 0, 19, 26, 1, 1}}, 1534},
    {"snipe_3", 64, 64, 78, {{15, 6, 0, 20, 15, 11, 1, 6}, {45, 6, 19, 20, 16, 11, 2, 6}, {99, 6, 0, 20, 15, 11, 1, 6}}, 1534},
    {"snipe_4", 64, 64, 78, {{14, 6, 73, 16, 22, 9, 2, 7}}, 1534},
    {"tallbuild256", 128, 128, 86, {{12, 10, 64, 54, 37, 35, 2, 2}}, -1, -1, -1, 0, true},
    {"tallbuildb256", 128, 128, 86, {{6, 8, 21, 62, 12, 39, 6, 2}}, -1, -1, -1, 0, true},
    {"tenbeige128", 128, 128, 86, {{33, 17, 0, 58, 62, 33, 1, 2}}, -1, -1, -1, 0, true},
    {"tenbronhicol256128", 128, 128, 86, {{31, 25, 47, 58, 19, 27, 2, 2}}, -1, -1, -1, 0, true},
    {"tencreme4_128", 64, 64, 86, {{39, 31, 0, 0, 47, 52, 1, 1}}, -1, -1, -1, 0, true},
    {"tendblue2_128", 64, 64, 86, {{39, 27, 0, 0, 45, 62, 1, 1}}, -1, -1, -1, 0, true},
    {"tendbrown5_128", 64, 64, 86, {{41, 27, 0, 0, 43, 58, 1, 1}}, -1, -1, -1, 0, true},
    {"tenreditaly128", 128, 128, 86, {{14, 22, 63, 67, 34, 31, 2, 2}}, -1, -1, -1, 0, true},
    {"tenstripe256128", 128, 128, 86, {{35, 23, 31, 58, 19, 29, 3, 2}}, -1, -1, -1, 0, true},
    {"tenterr2_128", 64, 64, 86, {{41, 35, 0, 0, 43, 47, 1, 1}}, -1, -1, -1, 0, true},
    {"tenwhite128", 128, 128, 86, {{27, 17, 54, 58, 21, 31, 2, 2}}, -1, -1, -1, 0, true},
    {"tenz256", 128, 128, 86, {{21, 25, 60, 58, 29, 33, 2, 2}}, -1, -1, -1, 0, true},
    {"uper_floors_1128", 128, 128, 78, {{24, 5, 35, 71, 15, 30, 3, 2}}, 1447},
    {"uper_floors_1_high", 128, 128, 86, {{23, 4, 35, 68, 17, 35, 3, 2}}, -1, -1, -1, 0, true},
    {"uper_floors_1_high128", 128, 128, 86, {{23, 4, 35, 68, 17, 35, 3, 2}}, -1, -1, -1, 0, true},
    {"window1064hv", 128, 128, 86, {{8, 9, 59, 0, 52, 106, 2, 1}}, -1, -1, -1, 0, true},
    {"window1164hv", 64, 64, 86, {{5, 6, 62, 60, 54, 50, 2, 2}}, -1, -1, -1, 0, true},
    {"window1264hv", 64, 64, 86, {{16, 11, 0, 0, 96, 104, 1, 1}}, -1, -1, -1, 0, true},
    {"window29_64hv", 64, 64, 86, {{6, 30, 42, 29, 33, 23, 3, 3}}, -1, -1, -1, 0, true},
    // Existing glass on Kenji's pyramid and podium.
    {"window59_64hv", 64, 64, 0, {{4, 4, 64, 0, 56, 85, 2, 1}, {4, 98, 64, 0, 56, 27, 2, 1}}, -1, 1568, 1540},
    {"window62b_64hv", 64, 64, 0, {{3, 5, 0, 37, 122, 32, 1, 2}}, -1, 1568},
    {"windowclosed", 128, 128, 86, {{20, 11, 0, 55, 87, 42, 1, 2}}, -1, -1, -1, 0, true},
    {"windowkb1_64", 64, 64, 76, {{11, 20, 59, 0, 40, 86, 2, 1}}, 1440},
    {"windowopen", 128, 128, 86, {{20, 11, 0, 0, 87, 42, 1, 1}}, -1, -1, -1, 0, true},
    {"windows1_com_256128", 128, 128, 86, {{24, 56, 51, 0, 23, 56, 2, 1}}, -1, -1, -1, 0, true},
    {"windows_com_5128", 128, 128, 86, {{11, 26, 41, 0, 19, 34, 3, 1}}, -1, -1, -1, 0, true},
};

constexpr bool FacadePanesFitAtlasTiles() {
    for(const auto& layout:FacadeLayouts){
        if(!layout.width || !layout.height || layout.warmPercent>=100 || layout.horizontalRoomPeriod>=16)return false;
        unsigned paneCount=0;
        for(const auto& grid:layout.groups){
            if(!grid.columns || !grid.rows)continue;
            if(!grid.width || !grid.height || grid.omittedRepeatV>=16 ||
               grid.x+(grid.columns-1)*grid.stepX+grid.width>128 ||
               grid.y+(grid.rows-1)*grid.stepY+grid.height>128 ||
               (grid.columns>1 && grid.stepX<grid.width) ||
               (grid.rows>1 && grid.stepY<grid.height))return false;
            paneCount+=grid.columns*grid.rows;
        }
        if(!paneCount || paneCount>255)return false;
    }
    return true;
}
static_assert(FacadePanesFitAtlasTiles(),"Window pane rectangles must fit their atlas tiles.");
}

namespace gta2k_pixel {
inline constexpr unsigned PaneTile = 128, PaneTilesAcross = 8;
inline constexpr unsigned PaneAtlasSize = PaneTile * PaneTilesAcross;

inline constexpr unsigned TilesPerPage = PaneTilesAcross * PaneTilesAcross;
inline constexpr unsigned PanePages = (std::size(FacadeLayouts) + TilesPerPage - 1) / TilesPerPage;
static_assert(std::size(FacadeLayouts) <= 255);

template <typename WriteRow>
void WriteFacadePaneRows(unsigned page, WriteRow writeRow)
{
    for (unsigned i = page*TilesPerPage; i < std::size(FacadeLayouts) && i < (page+1)*TilesPerPage; ++i) {
        const unsigned left = i % PaneTilesAcross * PaneTile;
        const unsigned top = (i % TilesPerPage) / PaneTilesAcross * PaneTile;
        unsigned pane = 0;
        for (const auto& grid : FacadeLayouts[i].groups)
            for (unsigned y = 0; y < grid.rows; ++y)
                for (unsigned x = 0; x < grid.columns; ++x) {
                    const unsigned startX = left + grid.x + x * grid.stepX;
                    const unsigned startY = top + grid.y + y * grid.stepY;
                    ++pane;
                    for (unsigned v = 0; v < grid.height; ++v)
                        writeRow(startX, startY + v, grid.width, grid.height, v, pane,
                                 (FacadeLayouts[i].horizontalRoomPeriod << 4) | grid.omittedRepeatV);
                }
    }
}

inline unsigned char FindFacadeTile(const char* texture, unsigned width, unsigned height, bool forever = false)
{
    const auto* begin = std::begin(FacadeLayouts);
    const auto* end = std::end(FacadeLayouts);
    const auto* found = std::lower_bound(begin, end, texture,
        [](const FacadeLayout& value, const char* name) { return _stricmp(value.texture, name) < 0; });
    if (found == end || _stricmp(found->texture, texture) || (found->foreverOnly && !forever)) return 0;
    // The classic PC cache also serves half-size LODs and full-size tenements.
    if (width != found->width || height != found->height) {
        if (!forever || width != height || (width != 32 && width != 64 && width != 128)) return 0;
    }
    return static_cast<unsigned char>(found - begin + 1);
}

inline constexpr float OfficeOccupancy(int model)
{
    // Dense curtain-wall texture repeats expose far more window slots than
    // the masonry layouts. Tune each detail level to a similar lit count.
    switch (model) {
    case 1441: // csky_skyscrp23
    case 1544: // lody_skyscrp23
        return .07f;
    case 1545: // lody_skyscrp26b has nearly twice the detailed pane count
        return .09f;
    case 1501: // lodscrapenew repeats more panes than skyscrapenew
        return .17f;
    default:
        return .22f;
    }
}

inline void ApplyFacadeTile(unsigned char tile, float warmth, float night, unsigned seed, float (&layout)[4], int model = -1)
{
    if (!tile) return;
    const auto& material = FacadeLayouts[tile - 1];
    const bool casino = material.casinoModel >= 0;
    if (casino && model != material.casinoModel && (model < 0 || model != material.casinoLodModel)) return;
    if (material.replacementModel >= 0 && material.replacementModel != model) return;
    const unsigned index = (tile - 1) % TilesPerPage;
    layout[0] = float(index % PaneTilesAcross) / PaneTilesAcross;
    layout[1] = float(index / PaneTilesAcross) / PaneTilesAcross;
    layout[2] = night;
    const float materialClass = casino ? 1536.f : material.replacementModel >= 0 ? 1280.f : 1024.f;
    const float profile = material.replacementModel >= 0 ? OfficeOccupancy(model) : warmth;
    layout[3] = materialClass + seed + profile;
}

inline void SelectFacadeWindow(const char* texture, unsigned width, unsigned height,
                               float night, unsigned seed, float (&layout)[4])
{
    const auto tile = FindFacadeTile(texture, width, height);
    if (tile) ApplyFacadeTile(tile, FacadeLayouts[tile - 1].warmPercent * .01f, night, seed, layout);
}
}
