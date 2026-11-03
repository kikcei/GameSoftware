#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include <utility>
#include <memory>

namespace Models
{
    struct Component;
}

class Renderer;
class SceneGraph;

// Placement is in tile space for world actors and pixels for screen actors.
struct ActorTransform
{
    double x = 0;
    double y = 0;
    double scale = 1;
};

enum class ActorLayer
{
    Ground,
    Decal,
    Object,
    Projectile,
    Interface
};

class Actor
{
public:

    using DrawFunction = std::function<void(Renderer&, const Actor&)>;
    using UpdateFunction = std::function<void(Actor&, float)>;

    explicit Actor(std::string name) : name(std::move(name))
    {
    }

    virtual ~Actor() = default;
    Actor(const Actor&) = delete;
    Actor& operator=(const Actor&) = delete;

    const std::string& Name() const
    {
        return name;
    }

    const ActorTransform& WorldTransform() const
    {
        return world;
    }

    const std::string& ParentName() const
    {
        return parent;
    }

    const std::vector<std::string>& Children() const
    {
        return children;
    }

    ActorTransform transform;
    ActorLayer layer = ActorLayer::Object;
    bool visible = true;
    bool enabled = true;
    // Evaluated after world transform, before sorting; false culls the subtree.
    std::function<bool(const Actor&)> inView;
    DrawFunction onDraw;
    UpdateFunction onUpdate;
    // Shared source meshes/rigs live in the renderer; this is the actor's visual playback state.
    std::shared_ptr<Models::Component> model;

    virtual void Update(float deltaTime)
    {
        if (onUpdate)
        {
            onUpdate(*this, deltaTime);
        }
    }

    virtual void Draw(Renderer& renderer) const
    {
        if (onDraw)
        {
            onDraw(renderer, *this);
        }
    }

private:

    friend class SceneGraph;
    std::string name;
    std::string parent;
    std::vector<std::string> children;
    std::vector<Actor*> childNodes;
    ActorTransform world;
    bool synchronized = false;
    std::uint64_t touched = 0;
    std::uint64_t order = 0;
};
