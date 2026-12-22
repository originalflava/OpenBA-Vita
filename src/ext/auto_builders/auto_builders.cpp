// ============================================================================
// src/ext/auto_builders/auto_builders.cpp -- NOT RETAIL. ext.auto_builders (auto_builders.h has the contract)
// ============================================================================

#include "ext/auto_builders/auto_builders.h"
#include "ext/auto_builders/auto_builders_rules.h"

#include "Component/CitizenComponent.h"
#include "Component/CitizenDescription.h"
#include "Component/WorkComponent.h"
#include "Component/WorkPlaceComponent.h"
#include "Entity/CitizenBehavior.h"
#include "Entity/ComponentEntity.h"
#include "Game/GameUpdateLoop.h"
#include "Game/Profession.h"
#include "Game/ProfessionList.h"

namespace Ext {
namespace AutoBuilders {

namespace {

double g_since = 0.0;

// The town's workplaces of `profession` (retail's tree, as professions_window.cpp walks it), or null.
const ProfessionBucket* BucketOf(const CitizenBehavior& town, const Profession* profession) {
    const ProfessionBucket* node = town.workplacesByProfession._root;
    while (node != nullptr) {
        const Profession* key = node->element.key;
        if (key == profession) return node;
        node = profession < key ? node->left : node->right;
    }
    return nullptr;
}

int32_t PlacesOf(const CitizenBehavior& town, const Profession* profession) {
    const ProfessionBucket* bucket = BucketOf(town, profession);
    if (bucket == nullptr) return 0;
    int32_t places = 0;
    for (int32_t i = 0; i < bucket->element.entities._size; ++i) {
        ComponentEntity* entity = bucket->element.entities._data[i].Get();
        WorkPlaceComponent* site = entity != nullptr ? entity->FindComponent<WorkPlaceComponent>() : nullptr;
        if (site == nullptr || site->isAccepting == 0) continue;
        WorkComponent* work = entity->FindComponent<WorkComponent>();
        if (work == nullptr) continue;
        if (work->workState == 0) work->workState = work->CalcMaxWorkers();
        places += work->workState;
    }
    return places;
}

// Retail's count: adults who are not at school.
int32_t HoldersOf(const CitizenBehavior& town, const Profession* profession) {
    int32_t holders = 0;
    for (int32_t i = 0; i < town.citizens._size; ++i) {
        const CitizenComponent* citizen = town.citizens._data[i].Get();
        if (citizen == nullptr || citizen->profession != profession || citizen->description == nullptr) continue;
        if (citizen->age < citizen->description->adultAge || citizen->school != nullptr) continue;
        ++holders;
    }
    return holders;
}

// The Professions window's "one more" (retail's ProfessionUI::HandleSpinner).
void AddOne(CitizenBehavior& town, Profession* profession) {
    ComponentEntity* found[2] = { nullptr, nullptr };
    town.FindAvailableBuilding(found, profession);
    ComponentEntity* site = found[0];
    CitizenComponent* citizen = nullptr;
    ComponentEntity* at = site;
    if (*town.FindWorkerToRelocate(&citizen, &at, profession) != nullptr) return;
    if (site != nullptr) {
        citizen = nullptr;
        at = site;
        if (*town.FindNearestHousedLaborer(&citizen, &at, profession) != nullptr) return;
    }
    citizen = nullptr;
    at = site;
    if (*town.FindLaborerFromFullestHouse(&citizen, &at, profession) != nullptr) return;
    citizen = nullptr;
    at = site;
    town.FindIdleLaborer(&citizen, &at, profession);
}

}  // namespace

void Tick(double seconds) {
    g_since += seconds;
    if (g_since < kEverySeconds) return;
    g_since = 0.0;
    GameUpdateLoop* game = GameUpdateLoop::_singleton;
    if (game == nullptr || game->m_citizenList == nullptr || game->m_professionList == nullptr) return;
    CitizenBehavior& town = *game->m_citizenList;
    Profession* builder = game->m_professionList->builderProfession;
    const Profession* laborer = game->m_professionList->laborerProfession;
    if (builder == nullptr || laborer == nullptr) return;

    Town now;
    now.places = PlacesOf(town, builder);
    if (now.places == 0 && Lent() == 0) return;
    now.builders = HoldersOf(town, builder);
    now.laborers = HoldersOf(town, laborer);
    const int32_t lent = StillLent(now, Lent());
    const int32_t step = Step(now, lent);
    if (step > 0) AddOne(town, builder);
    if (step < 0) town.RemoveWorker(builder);
    // What came of it, not what was asked.
    const int32_t change = step != 0 ? HoldersOf(town, builder) - now.builders : 0;
    SetLent(lent + change);
}

}  // namespace AutoBuilders
}  // namespace Ext
