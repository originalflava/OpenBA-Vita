// Dialog/GamepadOptions.rsc -- ext.gamepad's Options tab "Vita buttons" and its hint line (NOT RETAIL; authored for
// this port, src/ext).
//
// The tab is added after the Enhanced tab (src/ext/enhanced_tab/enhanced_tab.cpp) while the row is on. Controller:
// src/ext/gamepad/buttons_tab.cpp. The rows 1 to 24 of tablePadOptions are the actions of
// src/ext/gamepad/bindings.h, in the order of its enum: the controller fills the label of cell (0, y) and the button
// of cell (1, y) by their place. The look is the Options tabs' own (Options.rsc, SharedElements.rsc), as in
// Dialog/EnhancedOptions.rsc.

StringTable padStrings
{
	Entry _strings
	[
		{ String _name = "PadTab";			String _text = "Vita buttons"; }
		{ String _name = "PadValue";		String _text = "@0"; }
		{ String _name = "PadActions";		String _text = "Action"; }
		{ String _name = "PadButtons";		String _text = "Choose one to change it"; }
		{ String _name = "PadPointerSpeed";	String _text = "Pointer speed %"; }
		{ String _name = "PadCameraSpeed";	String _text = "Camera speed %"; }
		{ String _name = "PadSwapSticks";	String _text = "Swap the sticks"; }
		{ String _name = "PadInvert";		String _text = "Invert stick zoom"; }
		{ String _name = "PadHints";		String _text = "Button hints"; }
		{ String _name = "PadTouchBuild";	String _text = "Touch building"; }
		{ String _name = "PadReset";		String _text = "All of the above"; }
		{ String _name = "PadResetButton";	String _text = "Defaults"; }
	]
}

StringTable padOffOn
{
	Entry _strings
	[
		{ String _name = "Item0";		String _text = "Off";		}
		{ String _name = "Item1";		String _text = "On";		}
	]
}

// ext.touch_pan_confirm.
StringTable padTouchBuildItems
{
	Entry _strings
	[
		{ String _name = "Item0";		String _text = "At once";			}
		{ String _name = "Item1";		String _text = "Tap again to build";	}
	]
}

ButtonDescription buttonPadTab : "Options.rsc:buttonGame"
{
	Alignment _alignment = MidCenter;
	ElementDescription _content = "labelPadTab";
}

LabelDescription labelPadTab
{
	Alignment _alignment = MidCenter;

	int _bottomPad = 5;
	int _leftPad = 5;
	int _rightPad = 5;
	int _topPad = 5;

	int _minWidth = 40;
	int _minHeight = 40;

	Font _font = "Font\FontSmall.rsc";
	StringTable _stringTable = "GamepadOptions.rsc:padStrings";
	SpriteSheet _spriteSheet = "ExtensionsSprites.rsc";

	int _spacing = 2;
	LabelPosition _labelPosition = TextBottom;
	Alignment _textAlignment = MidCenter;

	String _text = "PadTab";
	String _spriteName = "ExtensionsGlyph_pad_tab";
}

ContainerDescription padOptions : "Options.rsc:gameOptions"
{
	ElementDescription _verticalScroll = "SharedElements.rsc:verticalScrollbar";
	ElementDescription _content = "tablePadOptions";
}

TableDescription tablePadOptions
{
	int _leftPad = 6;
	int _topPad = 4;
	int _rightPad = 2;
	int _bottomPad = 4;

	Alignment _alignment = TopLeft;

	int _width = 2;
	// One more than the last _y below: a row past it is dropped without a word.
	int _height = 32;

	TableItem _items
	[
		{ int _x = 0; int _y = 0; ElementDescription _element = "textPadActions"; }
		{ int _x = 0; int _y = 1; ElementDescription _element = "textPadAction"; }
		{ int _x = 0; int _y = 2; ElementDescription _element = "textPadAction"; }
		{ int _x = 0; int _y = 3; ElementDescription _element = "textPadAction"; }
		{ int _x = 0; int _y = 4; ElementDescription _element = "textPadAction"; }
		{ int _x = 0; int _y = 5; ElementDescription _element = "textPadAction"; }
		{ int _x = 0; int _y = 6; ElementDescription _element = "textPadAction"; }
		{ int _x = 0; int _y = 7; ElementDescription _element = "textPadAction"; }
		{ int _x = 0; int _y = 8; ElementDescription _element = "textPadAction"; }
		{ int _x = 0; int _y = 9; ElementDescription _element = "textPadAction"; }
		{ int _x = 0; int _y = 10; ElementDescription _element = "textPadAction"; }
		{ int _x = 0; int _y = 11; ElementDescription _element = "textPadAction"; }
		{ int _x = 0; int _y = 12; ElementDescription _element = "textPadAction"; }
		{ int _x = 0; int _y = 13; ElementDescription _element = "textPadAction"; }
		{ int _x = 0; int _y = 14; ElementDescription _element = "textPadAction"; }
		{ int _x = 0; int _y = 15; ElementDescription _element = "textPadAction"; }
		{ int _x = 0; int _y = 16; ElementDescription _element = "textPadAction"; }
		{ int _x = 0; int _y = 17; ElementDescription _element = "textPadAction"; }
		{ int _x = 0; int _y = 18; ElementDescription _element = "textPadAction"; }
		{ int _x = 0; int _y = 19; ElementDescription _element = "textPadAction"; }
		{ int _x = 0; int _y = 20; ElementDescription _element = "textPadAction"; }
		{ int _x = 0; int _y = 21; ElementDescription _element = "textPadAction"; }
		{ int _x = 0; int _y = 22; ElementDescription _element = "textPadAction"; }
		{ int _x = 0; int _y = 23; ElementDescription _element = "textPadAction"; }
		{ int _x = 0; int _y = 24; ElementDescription _element = "textPadAction"; }
		{ int _x = 0; int _y = 25; ElementDescription _element = "textPadPointerSpeed"; }
		{ int _x = 0; int _y = 26; ElementDescription _element = "textPadCameraSpeed"; }
		{ int _x = 0; int _y = 27; ElementDescription _element = "textPadSwapSticks"; }
		{ int _x = 0; int _y = 28; ElementDescription _element = "textPadInvert"; }
		{ int _x = 0; int _y = 29; ElementDescription _element = "textPadHints"; }
		{ int _x = 0; int _y = 30; ElementDescription _element = "textPadTouchBuild"; }
		{ int _x = 0; int _y = 31; ElementDescription _element = "textPadReset"; }

		{ int _x = 1; int _y = 0; ElementDescription _element = "textPadButtons"; }
		{ int _x = 1; int _y = 1; ElementDescription _element = "buttonPad"; }
		{ int _x = 1; int _y = 2; ElementDescription _element = "buttonPad"; }
		{ int _x = 1; int _y = 3; ElementDescription _element = "buttonPad"; }
		{ int _x = 1; int _y = 4; ElementDescription _element = "buttonPad"; }
		{ int _x = 1; int _y = 5; ElementDescription _element = "buttonPad"; }
		{ int _x = 1; int _y = 6; ElementDescription _element = "buttonPad"; }
		{ int _x = 1; int _y = 7; ElementDescription _element = "buttonPad"; }
		{ int _x = 1; int _y = 8; ElementDescription _element = "buttonPad"; }
		{ int _x = 1; int _y = 9; ElementDescription _element = "buttonPad"; }
		{ int _x = 1; int _y = 10; ElementDescription _element = "buttonPad"; }
		{ int _x = 1; int _y = 11; ElementDescription _element = "buttonPad"; }
		{ int _x = 1; int _y = 12; ElementDescription _element = "buttonPad"; }
		{ int _x = 1; int _y = 13; ElementDescription _element = "buttonPad"; }
		{ int _x = 1; int _y = 14; ElementDescription _element = "buttonPad"; }
		{ int _x = 1; int _y = 15; ElementDescription _element = "buttonPad"; }
		{ int _x = 1; int _y = 16; ElementDescription _element = "buttonPad"; }
		{ int _x = 1; int _y = 17; ElementDescription _element = "buttonPad"; }
		{ int _x = 1; int _y = 18; ElementDescription _element = "buttonPad"; }
		{ int _x = 1; int _y = 19; ElementDescription _element = "buttonPad"; }
		{ int _x = 1; int _y = 20; ElementDescription _element = "buttonPad"; }
		{ int _x = 1; int _y = 21; ElementDescription _element = "buttonPad"; }
		{ int _x = 1; int _y = 22; ElementDescription _element = "buttonPad"; }
		{ int _x = 1; int _y = 23; ElementDescription _element = "buttonPad"; }
		{ int _x = 1; int _y = 24; ElementDescription _element = "buttonPad"; }
		{ int _x = 1; int _y = 25; ElementDescription _element = "sliderPadPointer"; }
		{ int _x = 1; int _y = 26; ElementDescription _element = "sliderPadCamera"; }
		{ int _x = 1; int _y = 27; ElementDescription _element = "comboPadSwapSticks"; }
		{ int _x = 1; int _y = 28; ElementDescription _element = "comboPadInvert"; }
		{ int _x = 1; int _y = 29; ElementDescription _element = "comboPadHints"; }
		{ int _x = 1; int _y = 30; ElementDescription _element = "comboPadTouchBuild"; }
		{ int _x = 1; int _y = 31; ElementDescription _element = "buttonPadReset"; }
	]
}

TextDescription textPadOption
{
	Font _font = "Font\FontMedium.rsc";
	StringTable _stringTable = "GamepadOptions.rsc:padStrings";
	int _minWidth = 200;
	Color _color = 0xFFC0C0C0;
}

TextDescription textPadActions : "textPadOption" { String _text = "PadActions"; Color _color = 0xFFFFFFFF; int _topPad = 5; int _bottomPad = 3; }
TextDescription textPadButtons : "textPadOption" { String _text = "PadButtons"; Color _color = 0xFFFFFFFF; int _minWidth = 180; int _topPad = 5; int _bottomPad = 3; }
TextDescription textPadAction : "textPadOption" { String _text = "PadValue"; }
TextDescription textPadPointerSpeed : "textPadOption" { String _text = "PadPointerSpeed"; }
TextDescription textPadCameraSpeed : "textPadOption" { String _text = "PadCameraSpeed"; }
TextDescription textPadSwapSticks : "textPadOption" { String _text = "PadSwapSticks"; }
TextDescription textPadInvert : "textPadOption" { String _text = "PadInvert"; }
TextDescription textPadHints : "textPadOption" { String _text = "PadHints"; }
TextDescription textPadTouchBuild : "textPadOption" { String _text = "PadTouchBuild"; }
TextDescription textPadReset : "textPadOption" { String _text = "PadReset"; }

// An action's button, its chord the text.
ButtonDescription buttonPad : "SharedElements.rsc:buttonApply"
{
	int _minWidth = 180;
	ElementDescription _content = "textPadChord";
}

TextDescription textPadChord : "SharedElements.rsc:buttonApplyText"
{
	StringTable _stringTable = "GamepadOptions.rsc:padStrings";
	String _text = "PadValue";
}

ButtonDescription buttonPadReset : "SharedElements.rsc:buttonApply"
{
	ElementDescription _content = "textPadResetButton";
}

TextDescription textPadResetButton : "SharedElements.rsc:buttonApplyText"
{
	StringTable _stringTable = "GamepadOptions.rsc:padStrings";
	String _text = "PadResetButton";
}

SliderDescription sliderPadPointer : "Options.rsc:sliderUI"
{
	int _bottomPad = 2;
	int _minWidth = 180;
	ElementDescription _number = "Options.rsc:number";
}

SliderDescription sliderPadCamera : "Options.rsc:sliderUI"
{
	int _bottomPad = 2;
	int _minWidth = 180;
	ElementDescription _number = "Options.rsc:number";
}

ComboDescription comboPadSwapSticks : "Options.rsc:comboAutosave"
{
	int _minWidth = 180;
	int _bottomPad = 3;
	StringTable _initialData = "GamepadOptions.rsc:padOffOn";
}

ComboDescription comboPadInvert : "Options.rsc:comboAutosave"
{
	int _minWidth = 180;
	int _bottomPad = 3;
	StringTable _initialData = "GamepadOptions.rsc:padOffOn";
}

ComboDescription comboPadHints : "Options.rsc:comboAutosave"
{
	int _minWidth = 180;
	int _bottomPad = 3;
	StringTable _initialData = "GamepadOptions.rsc:padOffOn";
}

ComboDescription comboPadTouchBuild : "Options.rsc:comboAutosave"
{
	int _minWidth = 180;
	int _bottomPad = 3;
	StringTable _initialData = "GamepadOptions.rsc:padTouchBuildItems";
}

// The hint line (src/ext/gamepad/hints.cpp): what the buttons do here, at the top left (the toolbar has the
// bottom). The mouse passes through.
Dialog hints
{
	ElementDescription _rootElement = "padHintRoot";
}

GroupDescription padHintRoot
{
	Alignment _alignment = TopLeft;
	int _leftPad = 6;
	int _topPad = 4;
	ElementDescription _elements [ "textPadHintShade" "textPadHint" ]
}

// The same words in black, a pixel down and right: readable over snow and water without a frame.
TextDescription textPadHintShade
{
	Alignment _alignment = TopLeft;
	int _leftPad = 1;
	int _topPad = 1;
	Font _font = "Font\FontSmall.rsc";
	StringTable _stringTable = "GamepadOptions.rsc:padStrings";
	String _text = "PadValue";
	Color _color = 0xFF000000;
}

TextDescription textPadHint
{
	Alignment _alignment = TopLeft;
	Font _font = "Font\FontSmall.rsc";
	StringTable _stringTable = "GamepadOptions.rsc:padStrings";
	String _text = "PadValue";
	Color _color = 0xFFFFFFFF;
}
