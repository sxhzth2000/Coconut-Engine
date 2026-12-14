#include "serializer.h"
#include <assert.h>
namespace Coconut
{

    template<>
    Json Serializer::write(const char& instance)
    {
        return Json(instance);
    }
    template<>
    char& Serializer::read(const Json& json_context, char& instance)
    {
        assert(json_context.is_number());
        return instance = static_cast<char>(json_context.get<int>());
    }

    template<>
    Json Serializer::write(const int& instance)
    {
        return Json(instance);
    }
    template<>
    int& Serializer::read(const Json& json_context, int& instance)
    {
        assert(json_context.is_number());
        return instance = json_context.get<int>();
    }

    template<>
    Json Serializer::write(const unsigned int& instance)
    {
        return Json(static_cast<int>(instance));
    }
    template<>
    unsigned int& Serializer::read(const Json& json_context, unsigned int& instance)
    {
        assert(json_context.is_number());
        return instance = json_context.get<unsigned int>();
    }

    template<>
    Json Serializer::write(const float& instance)
    {
        return Json(instance);
    }
    template<>
    float& Serializer::read(const Json& json_context, float& instance)
    {
        assert(json_context.is_number());
        return instance = json_context.get<float>();
    }

    template<>
    Json Serializer::write(const double& instance)
    {
        return Json(instance);
    }
    template<>
    double& Serializer::read(const Json& json_context, double& instance)
    {
        assert(json_context.is_number());
        return instance = json_context.get<double>();
    }

    template<>
    Json Serializer::write(const bool& instance)
    {
        return Json(instance);
    }
    template<>
    bool& Serializer::read(const Json& json_context, bool& instance)
    {
        assert(json_context.is_boolean());
        return instance = json_context.get<bool>();
    }

    template<>
    Json Serializer::write(const std::string& instance)
    {
        return Json(instance);
    }
    template<>
    std::string& Serializer::read(const Json& json_context, std::string& instance)
    {
        assert(json_context.is_string());
        return instance = json_context.get<std::string>();
    }

    // template<>
    // Json Serializer::write(const Reflection::object& instance)
    //{
    // return Json::object();
    //}
    // template<>
    // Reflection::object& Serializer::read(const Json& json_context, Reflection::object& instance)
    //{
    //	return instance;
    //}

    // ---- glm 类型 ----
    template<>
    Json Serializer::write(const glm::vec2& instance) {
        return Json::array({instance.x, instance.y});
    }
    template<>
    glm::vec2& Serializer::read(const Json& json_context, glm::vec2& instance) {
        assert(json_context.is_array() && json_context.size() >= 2);
        instance.x = json_context[0].get<float>();
        instance.y = json_context[1].get<float>();
        return instance;
    }

    template<>
    Json Serializer::write(const glm::vec3& instance) {
        return Json::array({instance.x, instance.y, instance.z});
    }
    template<>
    glm::vec3& Serializer::read(const Json& json_context, glm::vec3& instance) {
        assert(json_context.is_array() && json_context.size() >= 3);
        instance.x = json_context[0].get<float>();
        instance.y = json_context[1].get<float>();
        instance.z = json_context[2].get<float>();
        return instance;
    }

    template<>
    Json Serializer::write(const glm::vec4& instance) {
        return Json::array({instance.x, instance.y, instance.z, instance.w});
    }
    template<>
    glm::vec4& Serializer::read(const Json& json_context, glm::vec4& instance) {
        assert(json_context.is_array() && json_context.size() >= 4);
        instance.x = json_context[0].get<float>();
        instance.y = json_context[1].get<float>();
        instance.z = json_context[2].get<float>();
        instance.w = json_context[3].get<float>();
        return instance;
    }

    template<>
    Json Serializer::write(const glm::mat4& instance) {
        Json result = Json::array();
        for (int col = 0; col < 4; ++col) {
            for (int row = 0; row < 4; ++row) {
                result.push_back(instance[col][row]);
            }
        }
        return result;
    }
    template<>
    glm::mat4& Serializer::read(const Json& json_context, glm::mat4& instance) {
        assert(json_context.is_array() && json_context.size() >= 16);
        int index = 0;
        for (int col = 0; col < 4; ++col) {
            for (int row = 0; row < 4; ++row) {
                instance[col][row] = json_context[index++].get<float>();
            }
        }
        return instance;
    }

    //////////////////////////////////
    // template of generation coder
    //////////////////////////////////

    /*template<>
    Json Serializer::write(const ss& instance)
    {
        return Json();
    }
    template<>
    Json Serializer::write(const jkj& instance)
    {
        return Json();
    }

    template<>
    Json Serializer::write(const test_class& instance)
    {
        Json::array aa;
        for(auto& item: instance.c)
        {
            aa.emplace_back(Serializer::write(item));
        }
        ss jj;
        reflection::object* jjj1 = &jj;
        auto kkk = Serializer::write(jjj1);
        auto jjj = kkk.dump();
        return Json::object{
            {"a",Serializer::write(instance.a)},
            {"b",Serializer::write(instance.b)},
            {"c",aa}
        };
    }
    template<>
    test_class& Serializer::read(const Json& json_context, test_class& instance)
    {
        assert(json_context.is_object());
        Serializer::read(json_context["a"], instance.a);
        Serializer::read(json_context["b"], instance.b);

        assert(json_context["c"].is_array());
        auto cc = json_context["c"];
        instance.c.resize(cc.size());
        for (size_t index=0; index < cc.size();++index)
        {
            Serializer::read(cc[index], instance.c[index]);
        }
        return instance;
    }*/

    ////////////////////////////////////
} // namespace Coconut