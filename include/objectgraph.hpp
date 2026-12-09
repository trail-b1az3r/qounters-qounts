#pragma once

#include "UnityEngine/UI/MaskableGraphic.hpp"
#include "UnityEngine/UI/VertexHelper.hpp"
#include "custom-types/shared/macros.hpp"

DECLARE_CLASS_CODEGEN(QountersQounts, ObjectGraphGraphic, UnityEngine::UI::MaskableGraphic) {
    DECLARE_DEFAULT_CTOR();
    DECLARE_OVERRIDE_METHOD_MATCH(
        void,
        OnPopulateMesh,
        static_cast<void (UnityEngine::UI::Graphic::*)(UnityEngine::UI::VertexHelper*)>(&UnityEngine::UI::Graphic::OnPopulateMesh),
        UnityEngine::UI::VertexHelper* vh
    );
};
