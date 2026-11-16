#pragma once

#include "ModelAsset.h"
#include "ModelAppearance.h"
#include <memory>

namespace Models
{
    struct Selection
    {
        std::shared_ptr<const Asset> asset, animationSource;
        std::vector<int> meshes;
        std::vector<int> sharedBinding;
    };

    class Repository
    {
    public:

        Repository();
        ~Repository();
        bool Initialize();
        bool Ready() const;
        const Selection* Resolve(const std::string& meshId);
        std::vector<const Selection*> Assemble(const Appearance& appearance);
        Appearance DefaultAppearance(const std::string& persistentNpcId) const;
        std::string Role(const std::string& role, unsigned variant = 0) const;
        std::vector<std::string> RoleMeshIds() const;
        int MaterialIndex(const std::string& name);
        int MaterialCount() const;
        int PaletteRow(int paletteIndex) const;
        std::vector<Vec4> PalettePixels() const;
        std::size_t Revision() const;
        float MetersPerTile() const;
        float AnimationSpeedScale() const;
        float TransitionSeconds(const std::string& name) const;
        const std::wstring& PackPath() const;

    private:

        struct Impl;
        std::unique_ptr<Impl> impl;
    };
} // namespace Models
