#pragma once
#include "AssetLoader.h"
#include "ModelLibrary.h"

/**
 * Asset Loader implementation that returns only null handles, meant to be
 * used for a headless application
 */
class NullAssetLoader : public AssetLoader
{
public:
    NullAssetLoader() = default;

    MeshHandle CreateCube() override { return {}; }
    MeshHandle CreateMesh(const std::string&) override { return {}; }
    ModelHandle CreateModel(const std::string&) override { return {}; }
    const ModelLibrary& GetModelLibrary() const override { return modelLibrary; }
    uint32_t GetAnimationClip(const ModelHandle model, const std::string& clipName) const override { return {}; }
    TextureHandle CreateTexture(const std::string&) override { return {}; }
    MaterialHandle CreateMaterial(const MaterialDesc&) override { return {}; }
    CubeMapHandle CreateCubemap(const std::string&) override { return {}; }

private:
    /** Stays empty, because this loader loads nothing */
    ModelLibrary modelLibrary;
};
