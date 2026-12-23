#pragma once
#include <cstring>
namespace re3menu {
inline bool RowVisible(int row,int first,int visible,const char* key,bool fixedFooter){
 return row>=0 && ((fixedFooter && key && !std::strcmp(key,"FEDS_TB")) ||
     (row>=first && row-first<visible));
}
}
