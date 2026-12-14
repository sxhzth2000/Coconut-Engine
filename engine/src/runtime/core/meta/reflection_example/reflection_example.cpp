//
// 反射系统最简示例 —— 演示代码
//
// 使用步骤:
//   1. 把 player.h 加入 precompile/precompile.json
//   2. 运行 generate_reflection.bat 生成代码
//   3. 调用 reflectionExample()
//

#include "player.h"

#include "_generated/serializer/all_serializer.h"

#include "runtime/core/base/macro.h"
#include "runtime/core/meta/reflection/reflection_register.h"

#include <iostream>

namespace Coconut {

    void reflectionExample() {
        // 注册所有反射类型 (引擎启动时也会调用一次，重复调用安全)
        Reflection::TypeMetaRegister::metaRegister();

        // -------------------------------------------------------------------
        // 1. 自动序列化: 无需手写任何 write/read 代码
        // -------------------------------------------------------------------
        Player player;
        player.name   = "Alice";
        player.level  = 42;
        player.health = 88.5f;
        player.scores = {95, 87, 76};

        Json json = Serializer::write(player);
        std::string text = json.dump(2);
        std::cout << "[1] Serialized:\n" << text << "\n";

        // -------------------------------------------------------------------
        // 2. 自动反序列化
        // -------------------------------------------------------------------
        Player restored;
        Json parsed = Json::parse(text, nullptr, false);
        Serializer::read(parsed, restored);

        std::cout << "[2] Restored: name=" << restored.name
                  << " level=" << restored.level
                  << " health=" << restored.health << "\n";

        // -------------------------------------------------------------------
        // 3. 运行时反射: 通过类型名查询元数据，遍历字段
        // -------------------------------------------------------------------
        auto             meta = Reflection::TypeMeta::newMetaFromName("Player");
        Reflection::FieldAccessor* fields = nullptr;
        int count = meta.getFieldsList(fields);

        std::cout << "[3] Reflected " << count << " fields:\n";
        for (int i = 0; i < count; ++i) {
            std::cout << "    " << fields[i].getFieldTypeName() << " "
                      << fields[i].getFieldName() << "\n";
        }

        // -------------------------------------------------------------------
        // 4. 运行时读写字段: 通过名字取字段并修改
        // -------------------------------------------------------------------
        auto level_field = meta.getFieldByName("level");
        const auto level_name = level_field.getFieldName();
        if (level_name != nullptr && std::string(level_name) == "level") {
            int new_level = 99;
            level_field.set(&restored, &new_level);
            std::cout << "[4] Modified level -> " << restored.level << "\n";
        }
    }

}  // namespace Coconut

