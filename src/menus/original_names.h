#pragma once
// Names of properties in the scripts, as texts of the original program: a property keeps a pointer to its name. A "_" in front, which makes
// a property read-only, stands behind the name here.
#include "world/original.h"

namespace xmn::menus::name {
using world::OriginalText;
inline constexpr OriginalText ActionSystem{0x7fe040}, active{0x7fd830}, Alignment{0x7fd68c}, alignment{0x7fd1dc}, allowOnDisableItem{0x7fd6c8};
inline constexpr OriginalText alpha{0x7fc1d4}, Angle{0x7fc99c}, angle{0x7f953c}, arg2{0x7fd910}, ArrayElement{0x7fc80c}, autoHeight{0x7fd19c};
inline constexpr OriginalText autoRepeat{0x7fd7e8}, blue{0x7fc4fc}, BottomLeftColor{0x7fd4f8}, BottomRightColor{0x7fd4d4}, call_param_float{0x7fd8e8};
inline constexpr OriginalText call_param_int{0x7fd8d8}, call_param_string{0x7fd8fc}, Charset{0x7fd684}, charset{0x7fd388}, Color{0x7fd4cc};
inline constexpr OriginalText color{0x7fd67c}, ColorInner{0x7fd060}, ColorOuter{0x7fd054}, componentList{0x7fd10c}, ctrlBitField{0x7fd810};
inline constexpr OriginalText ctrlConnected_{0x7fd820}, ctrlConnected{0x7fa3a8}, curComponent_{0x7fd0fc}, curCtrl_{0x7fd804}, CurValue{0x7fd0b4};
inline constexpr OriginalText declared{0x7fd9c4}, DefaultMaterial{0x7fa37c}, disabledColor{0x7fd65c}, enableAnalogDir{0x7fd7f4};
inline constexpr OriginalText enableAnalogKey{0x7fa3c4}, enableBackspaceKey{0x7fd2e4}, EndArrow{0x7fd528}, green{0x7fc504}, Height{0x7fd4a0};
inline constexpr OriginalText Height_{0x7fd518}, height_{0x7fc97c}, height{0x7fd194}, HeightRepeat{0x7fd398}, hideSelectionOnLostFocus{0x7fd5a8};
inline constexpr OriginalText Horizontal{0x7fd618}, horizontal{0x7fd11c}, HorizontalSpacing{0x7fd604}, HSpacing{0x7fd314}, IncValue{0x7fd0c0};
inline constexpr OriginalText intervalMode{0x7fdff0}, intervalValue{0x7fdfe0}, Items{0x7fd654}, items{0x7fd32c}, languageID{0x7fa3d4};
inline constexpr OriginalText LastDir{0x7fd0ac}, LeftAxis_{0x7fd7dc}, lineCount_{0x7fd1b0}, lineOffset{0x7fd1bc}, loopMode{0x7fe000};
inline constexpr OriginalText Material{0x7fd4c0}, Material_Bottom{0x7fd3cc}, Material_BottomLeft{0x7fd3dc}, Material_BottomRight{0x7fd3b4};
inline constexpr OriginalText Material_Center{0x7fd400}, Material_Left{0x7fd410}, Material_Right{0x7fd3f0}, Material_Top{0x7fd434};
inline constexpr OriginalText Material_TopLeft{0x7fd444}, Material_TopRight{0x7fd420}, MatInnerID{0x7fd088}, MatOuterID{0x7fd094}, maxLen{0x7fd2f8};
inline constexpr OriginalText MaxValue{0x7fd0cc}, MinValue{0x7fd0d8}, monospace{0x7fd1c8}, multiFocus{0x7fa3b8}, OnAccept{0x7fd7ac};
inline constexpr OriginalText onAccept{0x7fd0e4}, OnCancel{0x7fd7a0}, onCancel{0x7fd26c}, OnChange{0x7fd58c}, onChange{0x7fd278}, OnCreate{0x7fc9d0};
inline constexpr OriginalText OnDestroy{0x7fc9c4}, OnDownKey{0x7fd718}, OnEnd{0x7fe00c}, onExitingFirstItem{0x7fd554}, onExitingLastItem{0x7fd540};
inline constexpr OriginalText OnGetFocus{0x7fd7c4}, onGetFocus{0x7fd290}, OnItemFocus{0x7fd578}, onItemFocus{0x7fd248}, OnItemSelect{0x7fd598};
inline constexpr OriginalText OnItemUnFocus{0x7fd568}, onItemUnFocus{0x7fd238}, onLeft{0x7fd6a8}, OnLeftKey{0x7fd700}, OnLeftMove{0x7fd6f4};
inline constexpr OriginalText OnLostFocus{0x7fd7b8}, onLostFocus{0x7fd284}, OnLTrig1{0x7fd768}, onLTrig1{0x7fd494}, OnLTrig2{0x7fd75c};
inline constexpr OriginalText onLTrig2{0x7fd488}, OnLTrig3{0x7fd750}, onLTrig3{0x7fd47c}, OnMove{0x7fd584}, onOk{0x7fd254}, OnOption{0x7fd794};
inline constexpr OriginalText OnOption1{0x7fd0a0}, onOption1{0x7fd6bc}, OnOption2{0x7fd788}, onOption2{0x7fd6b0}, onRight{0x7fd6a0};
inline constexpr OriginalText OnRightKey{0x7fd70c}, OnRightMove{0x7fd6e8}, OnRTrig1{0x7fd744}, onRTrig1{0x7fd470}, OnRTrig2{0x7fd738};
inline constexpr OriginalText onRTrig2{0x7fd464}, OnRTrig3{0x7fd72c}, onRTrig3{0x7fd458}, OnSelect{0x7fd774}, onSelectChar{0x7fd25c};
inline constexpr OriginalText OnSpecial{0x7fd6dc}, OnStart{0x7fd780}, OnUpdate{0x7fe014}, OnUpKey{0x7fd724}, paletteEntries{0x7fc98c};
inline constexpr OriginalText platformID{0x7fa3e8}, Position{0x7fc9b8}, Radius{0x7fd080}, ratio_{0x7fdfd8}, red{0x7fc50c}, RightAxis_{0x7fd7d0};
inline constexpr OriginalText Root{0x7fa3fc}, RowWidth{0x7fd320}, Scale{0x7fc9a4}, scale{0x7fd698}, screenHeight{0x7fa38c}, screenWidth{0x7fa39c};
inline constexpr OriginalText scrollOffset_{0x7fd5f4}, SelectedChar{0x7fd29c}, selectedColor{0x7fd66c}, selectedCoord_{0x7fd5c4};
inline constexpr OriginalText SelectedIndex{0x7fd5e4}, selectedIndex{0x7fd2ac}, selectedText{0x7fd5d4}, showCancel{0x7fd2bc}, showDel{0x7fd2d4};
inline constexpr OriginalText showEnd{0x7fd2dc}, showSpace{0x7fd2c8}, Spacing{0x7fd64c}, spacing{0x7fd390}, StartArrow{0x7fd534}, startDelay{0x7fe020};
inline constexpr OriginalText string{0x7fd300}, temp{0x7fd930}, text{0x7fd1d4}, TimeCurrent{0x7fd074}, TimeMax{0x7fd06c}, Tmp{0x7fb92c};
inline constexpr OriginalText TopLeftColor{0x7fd508}, TopRightColor{0x7fd4e8}, tracking{0x7fd640}, UScale{0x7fd4b8}, Visible{0x7fa6d4};
inline constexpr OriginalText VisibleCount{0x7fd630}, VScale{0x7fd4b0}, VSpacing{0x7fd308}, Width{0x7fd4a8}, Width_{0x7fd520}, width_{0x7fc984};
inline constexpr OriginalText width{0x7fd1a8}, WidthRepeat{0x7fd3a8}, WrapAround{0x7fd624}, wrapAround{0x7fd0f0}, x{0x7fc4ac}, y{0x7fc4a8};
inline constexpr OriginalText z{0x7fc4a4}, zguiLibrarySystem{0x7fb934};
} // namespace xmn::menus::name
