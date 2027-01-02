#pragma once
#include <vector>

#include "core/Handles.h"
#include "core/Model.h"

/**
 * Every loaded model: its mesh, its submeshes and its animation. An entity holds only a ModelHandle,
 * so all entities with the same model share one entry.
 */
class ModelLibrary
{
public:
    /**
     * @param model the model to keep
     * @return the handle that names it from now on
     */
    ModelHandle Add(ModelAsset model);

    /**
     * @param model a handle this library returned
     * @return the model it names. Do not keep the reference, because the next Add can move the models
     */
    const ModelAsset& Get(ModelHandle model) const;

private:
    /** Every model, in the order they were added. A handle is a position in this list */
    std::vector<ModelAsset> models;
};

/**
 * Lets a system find the model behind a handle. The scene inserts it when it is created.
 * @remarks @c DOCS::Resource
 */
struct ModelLibrarySource
{
    const ModelLibrary* library = nullptr;
};
