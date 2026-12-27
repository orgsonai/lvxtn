//!HOOK MAINPRESUB
//!BIND HOOKED
//!DESC lvxtn 左右を反転
vec4 hook()
{
    return HOOKED_tex(vec2(1.0 - HOOKED_pos.x, HOOKED_pos.y));
}
