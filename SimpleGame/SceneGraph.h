#pragma once

#include "Actor.h"
#include "Renderer.h"
#include <algorithm>
#include <map>
#include <memory>
#include <stdexcept>
#include <unordered_set>

// Owns retained actors; hierarchy and painter ordering are separate concerns.
class SceneGraph
{
public:

    SceneGraph()
    {
        auto root = std::make_unique<Actor>("root");
        nodes.emplace("root", std::move(root));
    }

    Actor* Find(const std::string& name)
    {
        auto found = nodes.find(name);
        return found == nodes.end() ? nullptr : found->second.get();
    }

    Actor& Ensure(const std::string& name, const std::string& parent = "root")
    {
        RequireMutable();
        Actor* actor = Find(name);

        if (!actor)
        {
            Actor* owner = Find(parent);
            if (!owner)
            {
                throw std::logic_error("SceneGraph: parent does not exist");
            }
            auto created = std::make_unique<Actor>(name);
            created->parent = parent;
            created->order = ++nextOrder;
            actor = created.get();
            nodes.emplace(name, std::move(created));
            owner->children.push_back(name);
            owner->childNodes.push_back(actor);
        }
        else if (name != "root" && actor->parent != parent)
        {
            if (!Reparent(name, parent))
            {
                throw std::logic_error("SceneGraph: invalid parent or cycle");
            }
        }

        if (syncing)
        {
            if (!actor->synchronized)
            {
                actor->synchronized = true;
                synchronizedNodes.insert(actor);
            }
            actor->touched = generation;
        }
        return *actor;
    }

    bool Reparent(const std::string& name, const std::string& parent)
    {
        RequireMutable();
        Actor* actor = Find(name);
        Actor* owner = Find(parent);
        if (!actor || !owner || name == "root")
        {
            return false;
        }

        for (Actor* cursor = owner; cursor; cursor = Find(cursor->parent))
        {
            if (cursor == actor)
            {
                return false;
            }
        }

        Unlink(*actor);
        actor->parent = parent;
        owner->children.push_back(name);
        owner->childNodes.push_back(actor);
        return true;
    }

    void Remove(const std::string& name)
    {
        RequireMutable();
        Actor* actor = Find(name);
        if (!actor || name == "root")
        {
            return;
        }
        Unlink(*actor);
        EraseSubtree(*actor);
    }

    // Synchronization keeps identity while retiring unloaded/dead presentation actors.
    void BeginSync()
    {
        RequireMutable();
        syncing = true;
        ++generation;
    }

    void EndSync()
    {
        RequireMutable();
        std::vector<std::string> stale;
        for (const Actor* actor : synchronizedNodes)
        {
            if (actor->touched != generation)
            {
                stale.push_back(actor->name);
            }
        }
        for (const auto& name : stale)
        {
            Remove(name);
        }
        syncing = false;
    }

    // Static descendants live until their owning chunk is explicitly removed.
    void RetainChildren(const std::string& name)
    {
        RequireMutable();
        Actor* actor = Find(name);
        if (!actor)
        {
            return;
        }
        for (Actor* child : actor->childNodes)
        {
            RetainNode(*child);
        }
    }

    void RetainSubtree(const std::string& name)
    {
        RequireMutable();
        if (Actor* actor = Find(name))
        {
            RetainNode(*actor);
        }
    }

    void Update(float deltaTime)
    {
        Traversal traversal(*this);
        UpdateNode(*Find("root"), ActorTransform(), deltaTime, true);
    }

    void PrepareDraw()
    {
        Traversal traversal(*this);
        drawList.clear();
        interfaceList.clear();
        Collect(*Find("root"), ActorTransform(), true);
        // Actor creation order is unique, so the comparator already provides every tie-break.
        // In-place sorting avoids stable_sort's temporary allocation on every frame.
        std::sort(drawList.begin(), drawList.end(),
                  [](const Actor* a, const Actor* b)
                  {
                      if (a->layer != b->layer)
                      {
                          return a->layer < b->layer;
                      }
                      if (a->layer == ActorLayer::Object)
                      {
                          double depthA = a->world.x + a->world.y;
                          double depthB = b->world.x + b->world.y;
                          if (depthA != depthB)
                          {
                              return depthA < depthB;
                          }
                      }
                      return a->order < b->order;
                  });

        std::sort(interfaceList.begin(), interfaceList.end(),
                  [](const Actor* a, const Actor* b)
                  {
                      return a->order < b->order;
                  });
    }

    // Prepare once, then consume world and UI lists around post-processing.
    void Draw(Renderer& renderer, bool interfacePass)
    {
        Traversal traversal(*this);

        struct CanvasScope
        {
            Renderer& renderer;
            ActorTransform saved;

            ~CanvasScope()
            {
                renderer.canvasTransform = saved;
            }
        } scope{renderer, renderer.canvasTransform};

        for (const Actor* actor : interfacePass ? interfaceList : drawList)
        {
            if (!interfacePass && actor->layer >= ActorLayer::Projectile)
            {
                renderer.FlushWorldModels();
            }
            renderer.canvasTransform = interfacePass ? actor->world : ActorTransform();
            actor->Draw(renderer);
        }
    }

    std::size_t Size() const
    {
        return nodes.size();
    }

    std::uint64_t CreatedCount() const
    {
        return nextOrder;
    }

    std::uint64_t RemovedCount() const
    {
        return removedCount;
    }

    std::size_t VisibleCount() const
    {
        return drawList.size() + interfaceList.size();
    }

private:

    std::map<std::string, std::unique_ptr<Actor>> nodes;
    std::vector<Actor*> drawList;
    std::vector<Actor*> interfaceList;
    std::unordered_set<Actor*> synchronizedNodes;
    std::uint64_t generation = 0, nextOrder = 0;
    std::uint64_t removedCount = 0;
    bool traversing = false;
    bool syncing = false;

    struct Traversal
    {
        SceneGraph& graph;

        explicit Traversal(SceneGraph& graph) : graph(graph)
        {
            graph.RequireMutable();
            graph.traversing = true;
        }

        ~Traversal()
        {
            graph.traversing = false;
        }
    };

    void RequireMutable() const
    {
        if (traversing)
        {
            throw std::logic_error("SceneGraph: change hierarchy outside traversal");
        }
    }

    void Unlink(Actor& actor)
    {
        Actor* owner = Find(actor.parent);
        if (!owner)
        {
            return;
        }
        auto& links = owner->childNodes;
        links.erase(std::remove(links.begin(), links.end(), &actor), links.end());
        auto& children = owner->children;
        children.erase(std::remove(children.begin(), children.end(), actor.name), children.end());
    }

    void RetainNode(Actor& actor)
    {
        if (actor.synchronized)
        {
            actor.synchronized = false;
            synchronizedNodes.erase(&actor);
        }
        for (Actor* child : actor.childNodes)
        {
            RetainNode(*child);
        }
    }

    void EraseSubtree(Actor& actor)
    {
        // Only the subtree root needs unlinking from a surviving parent. Descendant links
        // die with their owners; erasing them one by one repeatedly shifted sibling arrays.
        const auto found = nodes.find(actor.name);
        for (Actor* child : actor.childNodes)
        {
            EraseSubtree(*child);
        }
        synchronizedNodes.erase(&actor);
        nodes.erase(found);
        ++removedCount;
    }

    void UpdateNode(Actor& actor, const ActorTransform& parent, float dt, bool parentEnabled)
    {
        bool active = parentEnabled && actor.enabled;
        if (!active)
        {
            return;
        }
        actor.world = {parent.x + actor.transform.x * parent.scale,
                       parent.y + actor.transform.y * parent.scale,
                       parent.scale * actor.transform.scale};
        actor.Update(dt);
        actor.world = {parent.x + actor.transform.x * parent.scale,
                       parent.y + actor.transform.y * parent.scale,
                       parent.scale * actor.transform.scale};
        for (Actor* child : actor.childNodes)
        {
            UpdateNode(*child, actor.world, dt, active);
        }
    }

    void Collect(Actor& actor, const ActorTransform& parent, bool parentVisible)
    {
        actor.world = {parent.x + actor.transform.x * parent.scale,
                       parent.y + actor.transform.y * parent.scale,
                       parent.scale * actor.transform.scale};
        bool shown = parentVisible && actor.visible;
        if (!shown || (actor.inView && !actor.inView(actor)))
        {
            return;
        }
        if (actor.onDraw)
        {
            (actor.layer == ActorLayer::Interface ? interfaceList : drawList).push_back(&actor);
        }
        for (Actor* child : actor.childNodes)
        {
            Collect(*child, actor.world, shown);
        }
    }
};
