// ============================================================================
// src/ext/gamepad/targets.cpp -- NOT RETAIL. ext.gamepad's walk over the open windows (targets.h)
// ============================================================================

#include "ext/gamepad/targets.h"

#include "object/Internal.h"
#include "object/TypeInfo.h"
#include "ui/ButtonElement.h"
#include "ui/ClipRegionElement.h"
#include "ui/ComboDialog.h"
#include "ui/ContainerElement.h"
#include "ui/DialogInstance.h"
#include "ui/EditElement.h"
#include "ui/Element.h"
#include "ui/ListElement.h"
#include "ui/RibbonElement.h"
#include "ui/ScrollElement.h"
#include "ui/SliderElement.h"
#include "ui/TabElement.h"
#include "ui/ToolTipDialog.h"
#include "ui/UserInterface.h"
#include "video/Device.h"

#include <cstring>

namespace Ext {
namespace Gamepad {

namespace {

constexpr int32_t kEscapeKey = 8;   // GameKey::Cancel: the key a dialog's own back button listens to

struct Around {
    UI::DialogInstance* dialog = nullptr;
    float scale = 1.0f;
    UI::ContainerElement* list = nullptr;
    int32_t listId = -1;
    bool title = false;
    Rect window;
};

bool Named(const UI::Element* e, const char* name) {
    return e->_name != nullptr && std::strcmp(e->_name, name) == 0;
}

template <typename T>
T* As(UI::Element* e) {
    return ::Object::IsDerivedFromNullSafe(e, T::TypeId()) ? static_cast<T*>(e) : nullptr;
}

Rect Scaled(int32_t left, int32_t top, int32_t right, int32_t bottom, float k) {
    Rect r;
    r.left = static_cast<int32_t>(static_cast<float>(left) * k);
    r.top = static_cast<int32_t>(static_cast<float>(top) * k);
    r.right = static_cast<int32_t>(static_cast<float>(right) * k);
    r.bottom = static_cast<int32_t>(static_cast<float>(bottom) * k);
    return r;
}

class Walker {
public:
    explicit Walker(Scan& out) : _out(out) {}

    void Walk(UI::Element* e, const Around& a) {
        if (e == nullptr || !e->IsVisible()) return;
        if (As<UI::ScrollElement>(e) != nullptr || As<UI::EditElement>(e) != nullptr) return;
        if (UI::ContainerElement* box = As<UI::ContainerElement>(e)) {
            Children(box->_children[0], Inside(box, a));
            return;
        }
        if (UI::ListElement* list = As<UI::ListElement>(e)) {
            Rows(list, a);
            return;
        }
        if (UI::ButtonElement* button = As<UI::ButtonElement>(e)) {
            if (button->IsEnabled()) Add(Kind::Button, HitRect(button, a.scale), button, a);
            return;
        }
        if (UI::SliderElement* slider = As<UI::SliderElement>(e)) {
            if (slider->IsEnabled()) Add(Kind::Slider, HitRect(slider, a.scale), nullptr, a);
            return;
        }
        if (UI::TabElement* tabs = As<UI::TabElement>(e)) {
            if (_out.tabs == nullptr) {
                _out.tabs = tabs;
                _out.tabScale = a.scale;
            }
        }
        if (IsRow(e)) Add(Kind::Row, HitRect(e, a.scale), nullptr, a);
        if (Named(e, "titleBar")) {
            Around title = a;
            title.title = true;
            Children(e, title);
            return;
        }
        Children(e, a);
    }

private:
    // A plain element that takes a press: a save, a scenario, the minimap. A window's title bar takes one too, to
    // be dragged by; an element with a tooltip raises events only for that.
    static bool IsRow(const UI::Element* e) {
        if ((e->_flags & UI::kElementFlagRaisesEvents) == 0 || (e->_flags & UI::kElementFlagToolTipValid) != 0)
            return false;
        return e->IsEnabled() && e->_elementId > 0;
    }

    void Children(UI::Element* e, const Around& a) {
        if (e == nullptr) return;
        for (int32_t i = 0; i < e->_children.GetSize(); ++i) Walk(e->_children[i], a);
    }

    Around Inside(UI::ContainerElement* box, const Around& a) {
        Around in = a;
        const UI::Element* clip = box->_children[0];
        if (clip == nullptr) return in;
        const Rect window = HitRect(clip, a.scale);
        in.window = Intersect(window, a.window);
        in.list = box;
        in.listId = _lists++;
        return in;
    }

    void Rows(UI::ListElement* list, const Around& a) {
        const UI::RibbonElement* ribbon = As<UI::RibbonElement>(list->_ribbon);
        if (ribbon == nullptr || list->_clip == nullptr) return;
        // The list's own container is the one around its clip region.
        Around in = a;
        if (UI::ContainerElement* box = As<UI::ContainerElement>(list->_clip->_parent)) {
            in = Inside(box, a);
        } else {
            in.window = Intersect(HitRect(list->_clip, a.scale), a.window);
        }
        int32_t off = 0;
        for (int32_t i = 0; i < ribbon->_children.GetSize() && i < ribbon->_extentsCount; ++i) {
            const int32_t extent = ribbon->_extentsData[i];
            const UI::Element* clip = list->_clip;
            const Rect r = ribbon->_vertical != 0
                               ? Scaled(clip->_layoutLeft, ribbon->_layoutTop + off, clip->_layoutRight,
                                        ribbon->_layoutTop + off + extent, a.scale)
                               : Scaled(ribbon->_layoutLeft + off, clip->_layoutTop,
                                        ribbon->_layoutLeft + off + extent, clip->_layoutBottom, a.scale);
            Add(Kind::Row, r, nullptr, in);
            off += extent + ribbon->_spacing;
        }
    }

    void Add(Kind kind, const Rect& r, UI::ButtonElement* button, const Around& a) {
        if (r.right <= r.left || r.bottom <= r.top) return;
        Spot s;
        s.rect = r;
        s.list = a.listId;
        s.visible = a.window.Contains(r.CentreX(), r.CentreY());
        // Out of a list nothing scrolls into view, and a window in front hides what is under it.
        if (!s.visible && a.list == nullptr) return;
        if (s.visible && Covered(a.dialog, r.CentreX(), r.CentreY())) return;
        Target t;
        t.kind = kind;
        t.dialog = a.dialog;
        t.button = button;
        t.list = a.list;
        t.title = a.title;
        t.window = a.window;
        t.scale = a.scale;
        _out.spots.push_back(s);
        _out.targets.push_back(t);
    }

    // A window in front of `dialog` lies over (x, y): UserInterface::GetFirstContainedDialog's test, without the
    // tooltip, which stands right beside the pointer and would hide the very control it is about.
    bool Covered(const UI::DialogInstance* dialog, int32_t x, int32_t y) const {
        for (UI::DialogInstance* d : _out.dialogs) {
            if (d == dialog) return false;
            const float k = UI::UserInterface::_extDialogScale != nullptr ? UI::UserInterface::_extDialogScale(d) : 1.0f;
            const int32_t dx = static_cast<int32_t>(static_cast<float>(x) / k);
            const int32_t dy = static_cast<int32_t>(static_cast<float>(y) / k);
            const UI::Element* root = d->_root.Get();
            const bool hit = (d->_flags & UI::kDialogFlagPerElementCapture) != 0
                                 ? root->Contains(dx, dy, d->_ui)
                                 : dx >= root->_layoutLeft && dx <= root->_layoutRight && dy >= root->_layoutTop &&
                                       dy <= root->_layoutBottom;
            if (hit) return true;
        }
        return false;
    }

    Scan& _out;
    int32_t _lists = 0;
};

}  // namespace

Rect HitRect(const UI::Element* element, float scale) {
    const UI::Element* r = element->_border != nullptr ? element->_border : element;
    return Scaled(r->_layoutLeft, r->_layoutTop, r->_layoutRight, r->_layoutBottom, scale);
}

void Collect(const UI::UserInterface* ui, Scan& out) {
    out = Scan();
    const ::Video::Device* screen = ::Video::Device::_singleton;
    if (screen == nullptr) return;
    Walker walker(out);
    for (auto* node = ui->_dialogs._tail; node != nullptr; node = node->prev) {
        UI::DialogInstance* d = node->element;
        if (d == nullptr) continue;
        UI::Element* root = d->_root.Get();
        const bool modal = (d->_flags & UI::kDialogFlagModal) != 0;
        if (root != nullptr && d != ui->_toolTipDialog && (d->_flags & UI::kDialogFlagNoMouseCapture) == 0) {
            out.dialogs.push_back(d);
            Around a;
            a.dialog = d;
            a.scale = UI::UserInterface::_extDialogScale != nullptr ? UI::UserInterface::_extDialogScale(d) : 1.0f;
            a.window.right = ui->UIScaled(screen->backBufferWidth);
            a.window.bottom = ui->UIScaled(screen->backBufferHeight);
            walker.Walk(root, a);
        }
        // An open list closes on the first press beside it: nothing under it can be reached either.
        if (modal || d->IsDerivedFrom(UI::ComboDialog::TypeId())) {
            out.modal = d;
            return;
        }
    }
}

UI::ButtonElement* BackButton(const Scan& scan, const UI::DialogInstance* dialog) {
    for (const Target& t : scan.targets) {
        if (t.dialog == dialog && t.button != nullptr && t.button->_keyIndex == kEscapeKey) return t.button;
    }
    for (const char* name : { "buttonCancel", "buttonNo", "buttonClose", "buttonOk" }) {
        for (const Target& t : scan.targets) {
            if (t.dialog == dialog && t.button != nullptr && Named(t.button, name)) return t.button;
        }
    }
    return nullptr;
}

UI::Element* TabButton(const UI::TabElement* tabs, int32_t index) {
    // TabElement::GetButtonIndex (0x1800da120): the strip's own three children first, then button and page in turn.
    const int32_t child = 3 + index * 2;
    if (index < 0 || index >= tabs->_tabCount || child >= tabs->_children.GetSize()) return nullptr;
    return tabs->_children[child];
}

}  // namespace Gamepad
}  // namespace Ext
