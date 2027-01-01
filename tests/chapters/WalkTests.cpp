#include "Walk.h"
#include <cmath>
using namespace rnc::chapters;

static void floorTile(Walk& w,float x,float height) {
    Point a{x,0,height},b{x+5,0,height},c{x+5,5,height},d{x,5,height};
    w.triangle(a,b,c);
    w.triangle(a,d,c);
}
int main() {
    Walk w(.3f,1.7f,.4f,45,25);
    Point pos{1,1,1};
    if (w.place(pos)) return 1;
    floorTile(w,0,0);
    floorTile(w,5,.25f);
    if (!w.place(pos) || pos.z!=0) return 2;
    w.move(pos,5,0,1);
    if (pos.x<5.9f || pos.z!=.25f) return 3;
    w.move(pos,6,0,1);
    if (pos.x>10.00001f || pos.x<9.8f) return 4;
    w.clear();
    floorTile(w,0,0);
    w.triangle({2,0,0},{2,5,0},{2,0,5});
    pos={1,1,0};
    w.move(pos,3,1,.5f);
    if (pos.x>1.71f || pos.y<1.4f) return 5;
    w.clear();
    floorTile(w,0,0);
    floorTile(w,0,3);
    pos={1,1,2.9f};
    if (!w.place(pos) || pos.z!=3) return 6;
    pos={1,1,.1f};
    if (!w.place(pos) || pos.z!=0) return 7;
    return 0;
}
