#include "runtime/function/scene/entity.h"
#include "runtime/function/scene/transform_hierarchy.h"

#include <algorithm>

namespace Blunder {

void Entity::addGroup(const eastl::string& name) {
  if (name.empty()) {
    return;
  }
  if (std::find(m_groups.begin(), m_groups.end(), name) != m_groups.end()) {
    return;
  }
  m_groups.push_back(name);
}

void Entity::removeGroup(const eastl::string& name) {
  m_groups.erase(std::remove(m_groups.begin(), m_groups.end(), name), m_groups.end());
}

bool Entity::isInGroup(const eastl::string& name) const {
  return std::find(m_groups.begin(), m_groups.end(), name) != m_groups.end();
}

Mat4 Entity::getLocalMatrix() const {
  return composeLocalMatrix(m_position, m_rotation, m_scale);
}

}  // namespace Blunder
