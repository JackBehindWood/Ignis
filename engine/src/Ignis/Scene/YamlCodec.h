#pragma once

#include "Ignis/Foundation/Foundation.h"
#include "Ignis/Math/Math.h"
#include "Ignis/Core/UUID.h"
#include "Ignis/Asset/Asset.h"
#include "Ignis/Scene/SceneCamera.h"
#include "yaml-cpp/yaml.h"

namespace YAML
{

template <>
struct convert<Ignis::Math::Vec2f>
{
    static Node encode(const Ignis::Math::Vec2f& v)
    {
        Node node;
        node.push_back(v.x);
        node.push_back(v.y);
        node.SetStyle(EmitterStyle::Flow);
        return node;
    }
    static bool decode(const Node& node, Ignis::Math::Vec2f& v)
    {
        if (!node.IsSequence() || node.size() != 2)
        {
            return false;
        }
        v.x = node[0].as<float>();
        v.y = node[1].as<float>();
        return true;
    }
};

template <>
struct convert<Ignis::Math::Vec3f>
{
    static Node encode(const Ignis::Math::Vec3f& v)
    {
        Node node;
        node.push_back(v.x);
        node.push_back(v.y);
        node.push_back(v.z);
        node.SetStyle(EmitterStyle::Flow);
        return node;
    }
    static bool decode(const Node& node, Ignis::Math::Vec3f& v)
    {
        if (!node.IsSequence() || node.size() != 3)
        {
            return false;
        }
        v.x = node[0].as<float>();
        v.y = node[1].as<float>();
        v.z = node[2].as<float>();
        return true;
    }
};

template <>
struct convert<Ignis::Math::Vec4f>
{
    static Node encode(const Ignis::Math::Vec4f& v)
    {
        Node node;
        node.push_back(v.x);
        node.push_back(v.y);
        node.push_back(v.z);
        node.push_back(v.w);
        node.SetStyle(EmitterStyle::Flow);
        return node;
    }
    static bool decode(const Node& node, Ignis::Math::Vec4f& v)
    {
        if (!node.IsSequence() || node.size() != 4)
        {
            return false;
        }
        v.x = node[0].as<float>();
        v.y = node[1].as<float>();
        v.z = node[2].as<float>();
        v.w = node[3].as<float>();
        return true;
    }
};

template <>
struct convert<Ignis::Math::Quatf>
{
    static Node encode(const Ignis::Math::Quatf& q)
    {
        Node node;
        node.push_back(q.x);
        node.push_back(q.y);
        node.push_back(q.z);
        node.push_back(q.w);
        node.SetStyle(EmitterStyle::Flow);
        return node;
    }
    static bool decode(const Node& node, Ignis::Math::Quatf& q)
    {
        if (!node.IsSequence() || node.size() != 4)
        {
            return false;
        }
        q.x = node[0].as<float>();
        q.y = node[1].as<float>();
        q.z = node[2].as<float>();
        q.w = node[3].as<float>();
        return true;
    }
};

template <>
struct convert<Ignis::Math::LinearColour>
{
    static Node encode(const Ignis::Math::LinearColour& v)
    {
        Node node;
        node.push_back(v.r);
        node.push_back(v.g);
        node.push_back(v.b);
        node.push_back(v.a);
        node.SetStyle(EmitterStyle::Flow);
        return node;
    }
    static bool decode(const Node& node, Ignis::Math::LinearColour& v)
    {
        if (!node.IsSequence() || node.size() != 4)
        {
            return false;
        }
        v.r = node[0].as<float>();
        v.g = node[1].as<float>();
        v.b = node[2].as<float>();
        v.a = node[3].as<float>();
        return true;
    }
};

} // namespace YAML

namespace Ignis::Math
{

inline YAML::Emitter& operator<<(YAML::Emitter& out, const Vec2f& v)
{
    return out << YAML::convert<Vec2f>::encode(v);
}
inline YAML::Emitter& operator<<(YAML::Emitter& out, const Vec3f& v)
{
    return out << YAML::convert<Vec3f>::encode(v);
}
inline YAML::Emitter& operator<<(YAML::Emitter& out, const Vec4f& v)
{
    return out << YAML::convert<Vec4f>::encode(v);
}
inline YAML::Emitter& operator<<(YAML::Emitter& out, const Quatf& v)
{
    return out << YAML::convert<Quatf>::encode(v);
}
inline YAML::Emitter& operator<<(YAML::Emitter& out, const LinearColour& v)
{
    return out << YAML::convert<LinearColour>::encode(v);
}

} // namespace Ignis::Math

namespace Ignis
{

template <typename T>
struct YamlCodec
{
    static YAML::Node Encode(const T& val);
    static T          Decode(const YAML::Node& node);
};

// Primitives
template <>
struct YamlCodec<float>
{
    static YAML::Node Encode(const float& val)
    {
        return YAML::Node(val);
    }
    static float Decode(const YAML::Node& node)
    {
        return node.as<float>();
    }
};

template <>
struct YamlCodec<double>
{
    static YAML::Node Encode(const double& val)
    {
        return YAML::Node(val);
    }
    static double Decode(const YAML::Node& node)
    {
        return node.as<double>();
    }
};

template <>
struct YamlCodec<bool>
{
    static YAML::Node Encode(const bool& val)
    {
        return YAML::Node(val);
    }
    static bool Decode(const YAML::Node& node)
    {
        return node.as<bool>();
    }
};

template <>
struct YamlCodec<int32_t>
{
    static YAML::Node Encode(const int32_t& val)
    {
        return YAML::Node(val);
    }
    static int32_t Decode(const YAML::Node& node)
    {
        return node.as<int32_t>();
    }
};

template <>
struct YamlCodec<uint32_t>
{
    static YAML::Node Encode(const uint32_t& val)
    {
        return YAML::Node(val);
    }
    static uint32_t Decode(const YAML::Node& node)
    {
        return node.as<uint32_t>();
    }
};

// String (= std::string)
template <>
struct YamlCodec<String>
{
    static YAML::Node Encode(const String& val)
    {
        return YAML::Node(val);
    }
    static String Decode(const YAML::Node& node)
    {
        return node.as<std::string>();
    }
};

// Math types
template <>
struct YamlCodec<Math::Vec2f>
{
    static YAML::Node Encode(const Math::Vec2f& val)
    {
        return YAML::convert<Math::Vec2f>::encode(val);
    }
    static Math::Vec2f Decode(const YAML::Node& node)
    {
        return node.as<Math::Vec2f>();
    }
};

template <>
struct YamlCodec<Math::Vec3f>
{
    static YAML::Node Encode(const Math::Vec3f& val)
    {
        return YAML::convert<Math::Vec3f>::encode(val);
    }
    static Math::Vec3f Decode(const YAML::Node& node)
    {
        return node.as<Math::Vec3f>();
    }
};

template <>
struct YamlCodec<Math::Vec4f>
{
    static YAML::Node Encode(const Math::Vec4f& val)
    {
        return YAML::convert<Math::Vec4f>::encode(val);
    }
    static Math::Vec4f Decode(const YAML::Node& node)
    {
        return node.as<Math::Vec4f>();
    }
};

template <>
struct YamlCodec<Math::Quatf>
{
    static YAML::Node Encode(const Math::Quatf& val)
    {
        return YAML::convert<Math::Quatf>::encode(val);
    }
    static Math::Quatf Decode(const YAML::Node& node)
    {
        return node.as<Math::Quatf>();
    }
};

template <>
struct YamlCodec<Math::LinearColour>
{
    static YAML::Node Encode(const Math::LinearColour& val)
    {
        return YAML::convert<Math::LinearColour>::encode(val);
    }
    static Math::LinearColour Decode(const YAML::Node& node)
    {
        return node.as<Math::LinearColour>();
    }
};

// UUID / AssetID (AssetID = UUID via typedef, no separate specialization needed)
template <>
struct YamlCodec<UUID>
{
    static YAML::Node Encode(const UUID& val)
    {
        return YAML::Node(static_cast<uint64_t>(val));
    }
    static UUID Decode(const YAML::Node& node)
    {
        return UUID(node.as<uint64_t>());
    }
};

template <>
struct YamlCodec<Vector<AssetID>>
{
    static YAML::Node Encode(const Vector<AssetID>& val)
    {
        YAML::Node node(YAML::NodeType::Sequence);
        for (const AssetID id : val)
        {
            node.push_back(YamlCodec<UUID>::Encode(id));
        }
        return node;
    }
    static Vector<AssetID> Decode(const YAML::Node& node)
    {
        Vector<AssetID> ids;
        for (const YAML::Node& item : node)
        {
            ids.push_back(YamlCodec<UUID>::Decode(item));
        }
        return ids;
    }
};

enum class MeshCategory : uint8_t;

template <>
struct YamlCodec<MeshCategory>
{
    static YAML::Node Encode(const MeshCategory& val)
    {
        return YAML::Node(static_cast<uint32_t>(val));
    }
    static MeshCategory Decode(const YAML::Node& node)
    {
        return static_cast<MeshCategory>(node.as<uint32_t>());
    }
};

// SceneCamera — delegates to the free functions in SceneCamera.cpp
template <>
struct YamlCodec<SceneCamera>
{
    static YAML::Node Encode(const SceneCamera& val)
    {
        return serialize_scene_camera(val);
    }
    static SceneCamera Decode(const YAML::Node& node)
    {
        return deserialize_scene_camera(node);
    }
};

} // namespace Ignis
