#pragma once
#include "FrontendViewport.h"
#include <cstdint>
namespace gta2k {
enum class MenuTextRole { Title,Body,Table,Caption,Footer };
// Shared frontend contract. Pages choose a semantic role, never a font/scale.
struct MenuStyle {
    static constexpr float TitleY=16,BodyTop=64,BodyBottom=406;
    static constexpr int RowStep=26,TableStep=14;
    static constexpr int SettingsStep=34,VisibleOptions=10,SettingsVisibleOptions=8;
    static constexpr float SettingsHelpTop=344,SettingsSliderFoot=20;
    static constexpr int TableTop=64,TableBodyTop=TableTop+RowStep,TableBottom=352;
    static constexpr float Left=0,Right=624,Gap=12,ValueInset=32;
    static constexpr float ValueColumn=400,ScrollInset=6;
    static constexpr float FooterTop=440,FooterStep=11,BackY=412;
    static constexpr float RootTop=208,RootHitWidth=144;
    static constexpr float MessageRight=576;
    static constexpr float Height(MenuTextRole role){
        return role==MenuTextRole::Title || role==MenuTextRole::Body?12.f:
            role==MenuTextRole::Table?9.f:6.f;
    }
    static constexpr float ScaleX(MenuTextRole role){return Height(role)/16.f;}
    static constexpr float ScaleY(MenuTextRole role){return Height(role)*.075f;}
};
}
class CRGBA;
void Gta2kMenuTextStyle(const gta2k::FrontendViewport&,gta2k::MenuTextRole);
// Physical coordinates and width; all faces use the native menu font scope.
void Gta2kMenuText(const gta2k::FrontendViewport&,float,float,const std::uint16_t*,float,
    gta2k::MenuTextRole,const CRGBA&,int alignment=0,float scale=1);
float Gta2kMenuTextFit(const gta2k::FrontendViewport&,const std::uint16_t*,float,gta2k::MenuTextRole);
float Gta2kMenuWrappedText(const gta2k::FrontendViewport&,float,float,const std::uint16_t*,float,
    gta2k::MenuTextRole,const CRGBA&,float maxHeight=100000);
