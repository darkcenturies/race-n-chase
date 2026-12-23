#pragma once
/* Native, scoped device state. No graphics object crosses the mod interface. */
class Re3UiClip {
 struct State;State* state=nullptr;
public:
 Re3UiClip(float left,float top,float right,float bottom) noexcept;
 ~Re3UiClip();
 bool Ready()const{return state!=nullptr;}
 Re3UiClip(const Re3UiClip&)=delete;
 Re3UiClip& operator=(const Re3UiClip&)=delete;
};
