
#include "template_manager.h"

void TemplateManager::loadTemplates(std::string path, std::string template_name)
{
    // 模板统一放在 engine/src/template/
    // 兼容两种传参: path 是 engine/src 时直接用 path/template;
    // path 是 engine/src/runtime 时用 path/../template。
    std::string template_path = path + "/template/" + template_name + ".mustache";
    if (!fs::exists(template_path)) {
        template_path = path + "/../template/" + template_name + ".mustache";
    }
    m_template_pool.insert_or_assign(template_name, Utils::loadFile(template_path));
}

std::string TemplateManager::renderByTemplate(std::string template_name, Mustache::data& template_data)
{
    if (m_template_pool.end() == m_template_pool.find(template_name))
    {
        return "";
    }
    Mustache::mustache tmpl(m_template_pool[template_name]);
    return tmpl.render(template_data);
}
