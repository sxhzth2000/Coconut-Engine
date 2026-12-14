// 变换组件实现
#include "transform_component.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace Coconut {
    glm::mat4 TransformComponent::localMatrix() const {
        // glTF 节点带过来的原始矩阵优先 (可能包含非 TRS 分解的变换)
        if (use_source_matrix) {
            return source_matrix;
        }

        glm::mat4 transform(1.0f);
        transform = glm::translate(transform, position);

        if (rotation != glm::vec3(0.0f)) {
            const glm::quat quat(rotation);
            transform *= glm::mat4_cast(quat);
        }

        transform = glm::scale(transform, scale);
        return transform;
    }
}  // namespace Coconut
