// ============================================================================
// src/ext/alert_cycle/building_words.cpp -- NOT RETAIL. building_words.h has the contract
// ============================================================================

#include "ext/alert_cycle/building_words.h"

#include "ui/String.h"
#include "ui/StringTable.h"
#include "object/External.h"
#include "system/String.h"
#include "Component/ComponentDescription.h"
#include "Component/NaturalResourceComponent.h"
#include "Component/StatusIconComponent.h"
#include "Component/ToolbarDescription.h"
#include "Entity/ComponentEntity.h"
#include "Game/GameUpdateLoop.h"
#include "Game/Map.h"

namespace Ext {
namespace AlertCycle {

ComponentEntity* BuildingAt(int32_t cell) {
    const GameUpdateLoop* game = GameUpdateLoop::_singleton;
    if (game == nullptr || game->m_game == nullptr) return nullptr;
    const Map& map = *game->m_game;
    if (cell < 0 || cell >= map.size * map.size) return nullptr;
    ComponentEntity* entity = nullptr;
    map.EntityAtCell(&entity, cell);
    if (entity == nullptr || entity->_description == nullptr) return nullptr;
    if (entity->FindComponent<NaturalResourceComponent>() != nullptr) return nullptr;
    return NameOf(*entity).empty() ? nullptr : entity;
}

std::string NameOf(const ComponentEntity& building) {
    if (building._description == nullptr) return std::string();
    const ToolbarDescription* desc = building._description->FindDescription<ToolbarDescription>();
    if (desc == nullptr || desc->_str1._data == nullptr) return std::string();
    if (desc->_stringTable == nullptr) return desc->_str1._data;
    const UI::String text(Object::ExternalPtr<UI::StringTable>(desc->_stringTable), desc->_str1);
    if (!text.IsValid()) return desc->_str1._data;
    const System::String plain = text;
    return plain._data != nullptr ? plain._data : "";
}

uint32_t IconOf(const ComponentEntity& building) {
    const StatusIconComponent* icon = building.FindComponent<StatusIconComponent>();
    return icon != nullptr ? icon->_geometry.activeMask : 0;
}

}  // namespace AlertCycle
}  // namespace Ext
