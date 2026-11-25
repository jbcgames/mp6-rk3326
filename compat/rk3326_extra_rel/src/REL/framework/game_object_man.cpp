// Keeps game objects in keyed groups and runs each group's update with its hooks.
#include <algorithm>
#include <functional>

#include "REL/framework/game_object_man.h"

static const char rcsid[] = "$Id: game_object_man.cpp,v 1.21 2004/09/09 12:24:38 saf Exp $";

static void forEachGameObject(GameObjectGroup *group, void (*callback)(GameObject *));

GameObjectManager::GameObjectManager() {}

GameObjectManager::~GameObjectManager()
{
    GroupMap::iterator position = groups.begin();
    GroupMap::iterator finish = groups.end();
    for (; position != finish; ++position) {
        GameObjectGroup *group = (*position).second;
        while (!group->empty()) delete group->back();
        delete (*position).second;
    }
}

void GameObjectManager::add(GameObject *object)
{
    GroupMap::iterator position = groups.find(object->getCategory());
    if (position == groups.end()) {
        position = groups.insert(
            GroupMap::value_type(object->getCategory(), new GameObjectGroup())).first;
    }
    GameObjectGroup *group = (*position).second;
    object->insert4(group);
}

static void updateGameObject(GameObject *object) { object->update(); }

void GameObjectManager::updateGroup(const GroupMap::value_type &entry)
{
    int category = entry.first;
    if (countGameObjects(category) == 0) return;
    if (preUpdate.count(category) != 0) preUpdate[category]();
    forEachGameObject(entry.second, updateGameObject);
    if (postUpdate.count(category) != 0) postUpdate[category]();
}

void updateGameObjects()
{
    GameObjectManager &manager = GameObjectManager::getChecked();
    std::for_each(manager.groups.begin(), manager.groups.end(),
                  std::bind1st(std::mem_fun(&GameObjectManager::updateGroup), &manager));
}

void setPreUpdateHook(int category, void (*hook)())
{
    GameObjectManager *manager = &GameObjectManager::getChecked();
    if (hook == 0) {
        manager->preUpdate.erase(category);
        return;
    }
    if (manager->preUpdate.count(category) == 0) {
        manager->preUpdate.insert(std::make_pair(category, hook));
        return;
    }
    manager->preUpdate[category] = hook;
}

void setPostUpdateHook(int category, void (*hook)())
{
    GameObjectManager *manager = &GameObjectManager::getChecked();
    if (hook == 0) {
        manager->postUpdate.erase(category);
        return;
    }
    if (manager->postUpdate.count(category) == 0) {
        manager->postUpdate.insert(std::make_pair(category, hook));
        return;
    }
    manager->postUpdate[category] = hook;
}

int countGameObjects(int category)
{
    GameObjectManager &manager = GameObjectManager::getChecked();
    GameObjectManager::GroupMap::iterator position = manager.groups.find(category);
    if (position == manager.groups.end()) return 0;
    return (*position).second->size();
}

void collectGameObjects(int category, std::vector<GameObject *> *list)
{
    list->clear();
    GameObjectManager &manager = GameObjectManager::getChecked();
    GameObjectManager::GroupMap::iterator position = manager.groups.find(category);
    if (position != manager.groups.end()) {
        GameObjectGroup *group = (*position).second;
        Node *end = static_cast<Node *>(group);
        for (Node *node = group->getNext(); node != end; node = node->link0) {
            list->push_back(static_cast<GameObject *>(node));
        }
    }
}

static void forEachGameObject(GameObjectGroup *group, void (*callback)(GameObject *))
{
    if (!group->empty()) {
        GameObjectGroup pending;
        group->moveAllTo(&pending);
        while (!pending.empty()) {
            GameObject *object = pending.begin();
            object->unlink();
            object->insert4(group);
            callback(object);
        }
    }
}
