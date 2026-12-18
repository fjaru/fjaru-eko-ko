#pragma once

#include "PluginProcessor.h"

#include "FalloffView.h"
#include "fjaru_ui/Editor.h"

/** fjaru-eko-ko's window: one page (MAIN + MOD), the map top left, the tiles in titled sections beside it. */
class EkoEditor final : public fjaru::ui::Editor
{
public:
    explicit EkoEditor (EkoProcessor&);
    FalloffView& getFalloffView() noexcept { return falloff; }
protected:
    void frameTick (const fjaru::ui::Frame& f) override { falloff.frame (f); }

private:
    FalloffView falloff;
};
