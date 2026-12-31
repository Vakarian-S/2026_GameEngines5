#include "core/ModelLibrary.h"

#include <cassert>
#include <utility>

ModelHandle ModelLibrary::Add(ModelAsset model)
{
    /* The new model's handle is its position in the list, so read the size before adding it */
    const ModelHandle handle{static_cast<std::uint32_t>(models.size())};
    models.push_back(std::move(model));
    return handle;
}

const ModelAsset& ModelLibrary::Get(const ModelHandle model) const
{
    assert(model.index < models.size());
    return models[model.index];
}
