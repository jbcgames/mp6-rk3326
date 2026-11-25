// The manager that keeps live game objects in category groups and updates them each frame.
#ifndef REL_FRAMEWORK_GAME_OBJECT_MAN_H
#define REL_FRAMEWORK_GAME_OBJECT_MAN_H

#include <map>
#include <vector>

#include "REL/framework/game_object.h"
#include "REL/framework/singleton.h"

// The list head of one category. Objects link in through their own node, so the head holds no
// object and doubles as the end position of the list.
struct GameObjectGroup : Node {
    GameObjectGroup() {}
    ~GameObjectGroup() {}
    Node *getNext() { return link0; }
    Node *getPrevious() { return link4; }
    GameObject *begin() { return empty() ? end() : static_cast<GameObject *>(getNext()); }
    GameObject *back() { return empty() ? end() : static_cast<GameObject *>(getPrevious()); }
    GameObject *end() { return static_cast<GameObject *>(static_cast<Node *>(this)); }
    bool empty() const { return link0 == this && link0 == link4; }
    int size()
    {
        int count = 0;
        for (Node *node = getNext(); node != static_cast<Node *>(this); node = node->link0) {
            ++count;
        }
        return count;
    }
};

// Owns the groups of live objects and the hooks that run around each group's update.
class GameObjectManager : public MinigameSingleton<GameObjectManager> {
public:
    typedef std::map<int, GameObjectGroup *> GroupMap;
    typedef std::map<int, void (*)()> HookMap;
    GroupMap groups;
    HookMap preUpdate;
    HookMap postUpdate;
    GameObjectManager();
    ~GameObjectManager();
    void add(GameObject *object);
    void updateGroup(const GroupMap::value_type &entry);
};

void updateGameObjects();
void setPreUpdateHook(int category, void (*hook)());
void setPostUpdateHook(int category, void (*hook)());
int countGameObjects(int category);
void collectGameObjects(int category, std::vector<GameObject *> *list);

#endif
