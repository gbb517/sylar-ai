#include "mcp_schema.h"
#include <sstream>

static bool IsTypeMatch(const Json::Value &v, const std::string &type)
{
    if (type == "string")
        return v.isString();
    if (type == "number")
        return v.isNumeric();
    if (type == "boolean")
        return v.isBool();
    if (type == "object")
        return v.isObject();
    if (type == "array")
        return v.isArray();
    return true; // unknown -> skip strict check
}

Json::Value ToJsonSchema(const MCPToolSchema &schema)
{
    Json::Value properties(Json::objectValue);
    Json::Value required(Json::arrayValue);

    for (const auto &p : schema.params)
    {
        Json::Value prop(Json::objectValue);
        prop["type"] = p.type;
        if (!p.description.empty())
        {
            prop["description"] = p.description;
        }
        if (p.defaultValue.has_value())
        {
            prop["default"] = *p.defaultValue;
        }
        properties[p.name] = prop;
        if (p.required)
        {
            required.append(p.name);
        }
    }

    Json::Value input(Json::objectValue);
    input["type"] = "object";
    input["properties"] = properties;
    if (!required.empty())
    {
        input["required"] = required;
    }
    return input;
}

bool ValidateArguments(const Json::Value &args, const MCPToolSchema &schema, std::string &error_msg)
{
    if (!args.isObject())
    {
        error_msg = "arguments must be an object";
        return false;
    }

    // Required & type check
    for (const auto &p : schema.params)
    {
        if (!args.isMember(p.name))
        {
            if (p.required)
            {
                error_msg = "missing required param: " + p.name;
                return false;
            }
            continue;
        }
        const auto &v = args[p.name];
        if (!IsTypeMatch(v, p.type))
        {
            error_msg = "param type mismatch: " + p.name;
            return false;
        }
    }
    return true;
}
