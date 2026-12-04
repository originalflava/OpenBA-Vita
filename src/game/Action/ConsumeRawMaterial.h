#pragma once
// ============================================================================
// src/game/Action/ConsumeRawMaterial.h — ENDGAME B.3.8 block ACT (B38_RULES.md D1-D5)
//
// `ConsumeRawMaterial`, an exe Action leaf, as a real C++ class with a compiler vtable.
// RETAIL (Application-x64.exe, B38_SLOTS.md §6):
//   reflected "ConsumeRawMaterial", parent "Action", ti 0x1401c5e88
//   create 0x1400220c0: MemAlloc(0x40, 8) + the inlined ctor
//   createInPlace = the IMPORTED `Internal::CreateInPlaceObject` (returns null);
//     the tree's in-place entry builds the object and that is KEPT (B8-13).
//   table 0x14015fc20, 10 slots; every slot not declared below is Action's (= parent)
// ============================================================================

#include <cstdint>
#include <cstddef>
#include "Action/Action.h"
#include "Object/exe_type.h"
#include "object/Internal.h"   // Object::InternalPtr<T>

class ComponentDescription;   // Component/ComponentDescription.h
class ComponentEntity;        // Entity/ComponentEntity.h

class ConsumeRawMaterial final : public Action {
    DECLARE_EXE_TYPE(ConsumeRawMaterial)

public:
    // One element of the +0x28 consume list (stride 0x10; Persist 0x1400c6120 serializes
    // the ExternalPtr then the int; +0x0C is the reserved count the append zeroes).
    struct Entry {
        ComponentDescription* material;   // +0x00 ExternalPtr<ComponentDescription>
        int32_t               count;      // +0x08
        int32_t               reserved;   // +0x0C
    };
    // The Array<Entry> header {data, count, capacity} as a POD (no ctor, no dtor: the
    // class's ctor zeroes it and its dtor frees it, as retail's 0x140022130 does).
    struct EntryList {
        Entry*  data;       // +0x00
        int32_t count;      // +0x08
        int32_t capacity;   // +0x0C
    };

    ConsumeRawMaterial();                                                   // create 0x1400220c0
    ConsumeRawMaterial(ComponentEntity* const* storage, ComponentDescription* material,
                       bool reserve);                                       // 0x1400c63b0
    explicit ConsumeRawMaterial(ComponentEntity* const* storage);   // 0x1400c6440
    // 0x1400c64b0: append {material, count} (reserving it in the storage first when +0x38 is set).
    void AddMaterial(ComponentDescription* material, int count);
    // Retail 0x140022130: frees the +0x28 consume list, then Action's dtor.
    ~ConsumeRawMaterial() override;                            // [0] 0x140022130 (frees the +0x28 list)
    void Persist(IO::Stream& stream) override;                       // [3] 0x1400c6120
    int  AbstractImpl(ActionStack* actionStack) override;             // [4] 0x1400c5f50
    void CheckEntity() override;                               // [8] 0x1400c5e30
    bool GetTarget(ComponentEntity** param) override;                      // [9] 0x1400c5f10

    // ---- fields, retail order (PUBLIC) ----
    Object::InternalPtr<ComponentEntity> _storageEntity;   // +0x20 storage entity (Persist checks ComponentEntity)
    // +0x28 Array<Entry> (H5: the raw triple as a POD; the dtor frees the data as retail's does)
    EntryList _materials;          // +0x28 consume list {data (stride 0x10), count +0x30, capacity +0x34}
    bool      _consumeReserved;          // +0x38 reserve flag (Persist: the bool overload)
    uint8_t   _pad39[7];         // +0x39 padding
};

RT_PIN_SIZE(sizeof(ConsumeRawMaterial::Entry), 0x10, "ConsumeRawMaterial consume-list stride 0x10");
RT_PIN_LAYOUT(offsetof(ConsumeRawMaterial::Entry, material) == 0x0, "Entry::material");
RT_PIN_LAYOUT(offsetof(ConsumeRawMaterial::Entry, count) == 0x08, "Entry +0x08");
RT_PIN_LAYOUT(offsetof(ConsumeRawMaterial::Entry, reserved) == 0x0C, "Entry +0x0C");
RT_PIN_SIZE(sizeof(ConsumeRawMaterial), 0x40, "ConsumeRawMaterial is 0x40 (create 0x1400220c0 MemAlloc)");
RT_PIN_LAYOUT(offsetof(ConsumeRawMaterial, _pad39) == 0x39, "ConsumeRawMaterial::_pad39");
RT_PIN_LAYOUT(alignof(ConsumeRawMaterial) == 8, "ConsumeRawMaterial is 8-aligned");
RT_PIN_LAYOUT(offsetof(ConsumeRawMaterial, _storageEntity) == 0x20, "ConsumeRawMaterial +0x20");
RT_PIN_LAYOUT(offsetof(ConsumeRawMaterial, _materials) == 0x28, "ConsumeRawMaterial +0x28");
RT_PIN_LAYOUT(offsetof(ConsumeRawMaterial, _materials.count) == 0x30, "ConsumeRawMaterial +0x30");
RT_PIN_LAYOUT(offsetof(ConsumeRawMaterial, _materials.capacity) == 0x34, "ConsumeRawMaterial +0x34");
RT_PIN_SIZE(sizeof(ConsumeRawMaterial::EntryList), 0x10, "Array<Entry> header");
RT_PIN_LAYOUT(offsetof(ConsumeRawMaterial::EntryList, data) == 0x0, "EntryList::data");
RT_PIN_LAYOUT(offsetof(ConsumeRawMaterial::EntryList, count) == 0x8, "EntryList::count");
RT_PIN_LAYOUT(offsetof(ConsumeRawMaterial::EntryList, capacity) == 0xC, "EntryList::capacity");
RT_PIN_LAYOUT(offsetof(ConsumeRawMaterial, _consumeReserved) == 0x38, "ConsumeRawMaterial +0x38");
