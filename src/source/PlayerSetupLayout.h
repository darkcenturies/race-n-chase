#pragma once
#include "FrontendViewport.h"
#include "MenuStyle.h"
namespace gta2k {
struct PlayerSetupLayout {
    static constexpr int BodyTop=MenuStyle::BodyTop,RowHeight=30;
    static constexpr int Rows=(MenuStyle::TableBottom-BodyTop)/RowHeight;
    static constexpr float ListEdge=610;
    static constexpr float ListTop=MenuStyle::BodyTop, ListLeft=336, ListBottom=480-MenuStyle::TableBottom, ListRight=640-ListEdge, DateRight=80;
    static constexpr float ScrollWidth=10, ScrollButtonHeight=17, PanelRight=MenuStyle::Right;
    static constexpr float SkinLeft=ListLeft;
    static constexpr float ScrollLeft=628, ScrollRight=ScrollLeft+ScrollWidth;
    static constexpr float TrackTop=ListTop+ScrollButtonHeight+1;
    static constexpr float TrackBottom=480-ListBottom-ScrollButtonHeight-1;
    static constexpr float ScrollHeight=TrackBottom-TrackTop;
    static constexpr float PreviewLeft=16, PreviewRight=274, PreviewTop=MenuStyle::BodyTop, PreviewBottom=MenuStyle::TableBottom;
    static constexpr float PreviewGround=PreviewBottom-8, PreviewHeight=2.f, PreviewRadius=.5f;
};
struct SkinScrollThumb { float top,bottom; };
inline SkinScrollThumb PlayerSetupThumb(int first,int count) {
    using L=PlayerSetupLayout;
    const int last=(std::max)(0,count-L::Rows);
    const float height=count>L::Rows?(std::max)(18.f,L::ScrollHeight*L::Rows/count):L::ScrollHeight;
    const float top=L::TrackTop+(last?(L::ScrollHeight-height)*(std::max)(0,(std::min)(first,last))/last:0);
    return {top,top+height};
}
enum class SkinMouseControl { None, Row, Up, Down, Track, Back };
struct SkinMouseHit {SkinMouseControl control=SkinMouseControl::None;int row=-1;};
inline SkinMouseHit PlayerSetupMouseHit(const FrontendViewport& view,float screenX,float screenY,
    int first,int count){
    using L=PlayerSetupLayout;
    const float x=(screenX-view.Left())*640/view.CanvasWidth(),y=screenY*480/view.height;
    const float right=640-L::ListRight,bottom=480-L::ListBottom;
    if(screenX>=view.ReferenceX(L::SkinLeft) && screenX<view.ReferenceX(L::SkinLeft)+view.SizeX(MenuStyle::RootHitWidth) &&
        y>=MenuStyle::BackY && y<MenuStyle::BackY+MenuStyle::RowStep)return {SkinMouseControl::Back};
    if(x>=L::ScrollLeft&&x<L::ScrollRight){
        if(y>=L::ListTop&&y<L::ListTop+L::ScrollButtonHeight+1)return {SkinMouseControl::Up};
        if(y>=bottom-L::ScrollButtonHeight-1&&y<bottom)return {SkinMouseControl::Down};
        if(y>=L::TrackTop&&y<L::TrackBottom)return {SkinMouseControl::Track};
    }
    if(x>=L::ListLeft&&x<right&&y>=L::BodyTop&&y<L::BodyTop+L::Rows*L::RowHeight){
        const int row=first+int((y-L::BodyTop)/L::RowHeight);
        if(row>=0&&row<count)return {SkinMouseControl::Row,row};
    }
    return {};
}
struct PreviewBounds { float low=0, high=1.8f, radius=.5f; };
struct PreviewPosition { float x,y,z; };
inline PreviewPosition PlacePlayerPreview(const FrontendViewport& view,float windowX,float windowY,const PreviewBounds& bounds){
    const float centerX=view.ReferenceX((PlayerSetupLayout::PreviewLeft+PlayerSetupLayout::PreviewRight)*.5f);
    const float groundY=view.ReferenceY(PlayerSetupLayout::PreviewGround);
    const float topY=view.ReferenceY(PlayerSetupLayout::PreviewTop);
    const float bottomY=view.ReferenceY(PlayerSetupLayout::PreviewBottom);
    const float width=view.ReferenceX(PlayerSetupLayout::PreviewRight)-view.ReferenceX(PlayerSetupLayout::PreviewLeft);
    // A shared human-sized envelope sets the camera distance for every skin.
    // Model width, hats and bind-pose arms must never change magnification.
    const float radius=PlayerSetupLayout::PreviewRadius;
    const float ground=1-2*groundY/view.height,top=1-2*topY/view.height,bottom=1-2*bottomY/view.height;
    const float horizontal=(radius/windowX+std::abs(1-2*centerX/view.width)*radius)*view.width/width;
    const float vertical=(PlayerSetupLayout::PreviewHeight+top*windowY*radius)/((top-ground)*windowY);
    const float floor=-bottom*radius/(ground-bottom);
    const float z=(std::max)({horizontal,vertical,floor})*1.08f+radius;
    return {(1-2*centerX/view.width)*windowX*z,
        ground*windowY*z-bounds.low,z};
}
}
