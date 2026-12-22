// Dialog/InspectBadge.rsc -- ext.inspect_badge's small sign under the building the pad points at (NOT RETAIL;
// authored for this port, src/ext).
//
// The game's own dialog frame around two lines: the building's name, and what works there or what it lacks. The mouse
// passes through. Controller: src/ext/inspect_badge/inspect_badge.cpp, which fills the two texts and moves the sign.

StringTable badgeStrings
{
	Entry _strings
	[
		{ String _name = "BadgeText";	String _text = "@0"; }
	]
}

Dialog resource
{
	ElementDescription _rootElement = "badgeRoot";
}

GroupDescription badgeRoot
{
	Alignment _alignment = TopLeft;
	ElementDescription _elements [ "SharedElements.rsc:dialogBorder" "badgeBody" ]
}

RibbonDescription badgeBody
{
	bool _vertical = true; int _cellPad = 1;
	int _leftPad = 12; int _rightPad = 12; int _topPad = 7; int _bottomPad = 8;
	ElementDescription _elements [ "textBadgeName" "textBadgeLine" ]
}

TextDescription textBadgeName
{
	Alignment _alignment = MidCenter;
	Font _font = "Font\FontMedium.rsc";
	StringTable _stringTable = "InspectBadge.rsc:badgeStrings";
	String _text = "BadgeText";
	Color _color = 0xFFFFFFFF;
}

TextDescription textBadgeLine
{
	Alignment _alignment = MidCenter;
	Font _font = "Font\FontSmall.rsc";
	StringTable _stringTable = "InspectBadge.rsc:badgeStrings";
	String _text = "BadgeText";
	Color _color = 0xFFC0C0C0;
}
