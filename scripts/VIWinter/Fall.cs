// One snowfall for everything: ground, props and cars all gather from these three values.
// blizzard (0..1) is set by the weather; air is the wind of this tick (UpdateAir).
using GTA;
public partial class VIWinter {
    float blizzard;
    // Fresh snow that comes down, metres of loose depth per second. 12.5 mm a minute in heavy snow, 3.6 times that in a full blizzard.
    float FallRate(){return gather*storm*SnowRate()*.000208f;}
    // Share of it that stays on something standing in the wind: loose powder is swept along above about 6 m/s.
    float Settles(float wind){return Clamp01(1.25f-.085f*wind);}
}
