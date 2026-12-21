#pragma once

#include "UnityEngine/UI/MaskableGraphic.hpp"
#include "UnityEngine/UI/VertexHelper.hpp"
#include "custom-types/shared/macros.hpp"
#include "main.hpp"
#include "qounters++/shared/options.hpp"

namespace QountersQounts {
    DECLARE_JSON_STRUCT(GraphOptions) {
        VALUE_DEFAULT(float, Width, 60);
        VALUE_DEFAULT(float, Height, 20);
        VALUE_DEFAULT(int, Bins, 60);
        VALUE_DEFAULT(int, Smoothing, 2);
        VALUE_DEFAULT(bool, Filled, true);
        VALUE_DEFAULT(float, LineWidth, 0.6);
        VALUE_DEFAULT(ConfigUtils::Color, WallColor, ConfigUtils::Color(0.8, 0.8, 0.8, 1));
        VALUE_DEFAULT(ConfigUtils::Color, BlueColor, ConfigUtils::Color(0.2, 0.45, 1, 1));
        VALUE_DEFAULT(ConfigUtils::Color, RedColor, ConfigUtils::Color(1, 0.25, 0.25, 1));
        VALUE_DEFAULT(ConfigUtils::Color, BombColor, ConfigUtils::Color(0, 0, 0, 1));
    };
}

DECLARE_CLASS_CODEGEN(QountersQounts, ObjectGraphGraphic, UnityEngine::UI::MaskableGraphic) {
    DECLARE_DEFAULT_CTOR();
    DECLARE_INSTANCE_METHOD(void, Update);
    DECLARE_OVERRIDE_METHOD_MATCH(
        void,
        OnPopulateMesh,
        static_cast<void (UnityEngine::UI::Graphic::*)(UnityEngine::UI::VertexHelper*)>(&UnityEngine::UI::Graphic::OnPopulateMesh),
        UnityEngine::UI::VertexHelper* vh
    );

   public:
    GraphOptions options;
    // the data version last drawn, compared every frame to know when to redraw
    int drawnVersion = -1;
};
