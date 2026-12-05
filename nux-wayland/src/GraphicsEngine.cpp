#include "nux/GraphicsEngine.h"

#include <cstring>

namespace nux
{
namespace
{

constexpr char const* kSolidVS = R"(
attribute vec2 a_pos;
uniform mat4 u_mvp;
uniform vec4 u_rect;
void main() {
  vec2 pos = u_rect.xy + a_pos * u_rect.zw;
  gl_Position = u_mvp * vec4(pos, 0.0, 1.0);
}
)";

constexpr char const* kSolidFS = R"(
precision mediump float;
uniform vec4 u_color;
void main() {
  gl_FragColor = u_color;
}
)";

constexpr char const* kTexVS = R"(
attribute vec2 a_pos;
varying vec2 v_uv;
uniform mat4 u_mvp;
uniform vec4 u_rect;
void main() {
  vec2 pos = u_rect.xy + a_pos * u_rect.zw;
  v_uv = a_pos;
  gl_Position = u_mvp * vec4(pos, 0.0, 1.0);
}
)";

constexpr char const* kTexFS = R"(
precision mediump float;
varying vec2 v_uv;
uniform sampler2D u_tex;
uniform float u_alpha;
void main() {
  vec4 c = texture2D(u_tex, v_uv);
  gl_FragColor = vec4(c.rgb, c.a * u_alpha);
}
)";

constexpr float kUnitQuad[8] = {
  0.0f, 0.0f,
  1.0f, 0.0f,
  0.0f, 1.0f,
  1.0f, 1.0f,
};

} // namespace

bool GraphicsEngine::Initialize(int viewport_width, int viewport_height, std::string* error_out)
{
  if (!solid_shader_.CompileAndLink(kSolidVS, kSolidFS, error_out))
    return false;
  if (!tex_shader_.CompileAndLink(kTexVS, kTexFS, error_out))
    return false;

  glGenBuffers(1, &quad_vbo_);
  glBindBuffer(GL_ARRAY_BUFFER, quad_vbo_);
  glBufferData(GL_ARRAY_BUFFER, sizeof(kUnitQuad), kUnitQuad, GL_STATIC_DRAW);
  glBindBuffer(GL_ARRAY_BUFFER, 0);

  SetViewport(viewport_width, viewport_height);
  return true;
}

void GraphicsEngine::Shutdown()
{
  while (!clip_stack_.empty())
    clip_stack_.pop();
  glDisable(GL_SCISSOR_TEST);

  if (quad_vbo_)
  {
    glDeleteBuffers(1, &quad_vbo_);
    quad_vbo_ = 0;
  }
  solid_shader_.Destroy();
  tex_shader_.Destroy();
}

void GraphicsEngine::BuildOrthoMatrix(float out[16], float left, float right, float bottom, float top) const
{
  std::memset(out, 0, sizeof(float) * 16);
  float rl = right - left;
  float tb = top - bottom;
  out[0]  = 2.0f / rl;
  out[5]  = 2.0f / tb;
  out[10] = -1.0f;
  out[12] = -(right + left) / rl;
  out[13] = -(top + bottom) / tb;
  out[15] = 1.0f;
}

void GraphicsEngine::SetViewport(int width, int height)
{
  vp_width_ = width > 0 ? width : 1;
  vp_height_ = height > 0 ? height : 1;
  glViewport(0, 0, vp_width_, vp_height_);
  // Top-left (0,0) origin matching Nux/Unity 2D UI coordinates
  BuildOrthoMatrix(ortho_, 0.0f, static_cast<float>(vp_width_),
                   static_cast<float>(vp_height_), 0.0f);
}

void GraphicsEngine::BeginFrame(Color const& clear_color)
{
  glViewport(0, 0, vp_width_, vp_height_);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDisable(GL_DEPTH_TEST);
  glClearColor(clear_color.red, clear_color.green, clear_color.blue, clear_color.alpha);
  glClear(GL_COLOR_BUFFER_BIT);
}

void GraphicsEngine::EndFrame()
{
  while (!clip_stack_.empty())
    PopClippingRectangle();
}

void GraphicsEngine::Paint2DQuadColor(Geometry const& geo, Color const& color)
{
  if (geo.IsNull() || !solid_shader_.IsValid())
    return;

  solid_shader_.Begin();
  solid_shader_.SetUniformMatrix4f("u_mvp", ortho_);
  solid_shader_.SetUniform4f("u_rect",
                             static_cast<float>(geo.x), static_cast<float>(geo.y),
                             static_cast<float>(geo.width), static_cast<float>(geo.height));
  solid_shader_.SetUniform4f("u_color", color.red, color.green, color.blue, color.alpha);

  GLint pos_loc = solid_shader_.GetAttribLocation("a_pos");
  glBindBuffer(GL_ARRAY_BUFFER, quad_vbo_);
  glEnableVertexAttribArray(static_cast<GLuint>(pos_loc));
  glVertexAttribPointer(static_cast<GLuint>(pos_loc), 2, GL_FLOAT, GL_FALSE, 0, nullptr);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  glDisableVertexAttribArray(static_cast<GLuint>(pos_loc));
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  solid_shader_.End();
}

void GraphicsEngine::Paint2DQuadTexture(Geometry const& geo, GLuint texture_id, float alpha)
{
  if (geo.IsNull() || !tex_shader_.IsValid() || texture_id == 0)
    return;

  tex_shader_.Begin();
  tex_shader_.SetUniformMatrix4f("u_mvp", ortho_);
  tex_shader_.SetUniform4f("u_rect",
                           static_cast<float>(geo.x), static_cast<float>(geo.y),
                           static_cast<float>(geo.width), static_cast<float>(geo.height));
  tex_shader_.SetUniform1i("u_tex", 0);
  GLint alpha_loc = tex_shader_.GetUniformLocation("u_alpha");
  if (alpha_loc >= 0)
    glUniform1f(alpha_loc, alpha);

  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, texture_id);

  GLint pos_loc = tex_shader_.GetAttribLocation("a_pos");
  glBindBuffer(GL_ARRAY_BUFFER, quad_vbo_);
  glEnableVertexAttribArray(static_cast<GLuint>(pos_loc));
  glVertexAttribPointer(static_cast<GLuint>(pos_loc), 2, GL_FLOAT, GL_FALSE, 0, nullptr);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  glDisableVertexAttribArray(static_cast<GLuint>(pos_loc));
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glBindTexture(GL_TEXTURE_2D, 0);
  tex_shader_.End();
}

void GraphicsEngine::PushClippingRectangle(Geometry const& rect)
{
  clip_stack_.push(rect);
  glEnable(GL_SCISSOR_TEST);
  // OpenGL glScissor y is bottom-up
  int gl_y = vp_height_ - (rect.y + rect.height);
  glScissor(rect.x, gl_y < 0 ? 0 : gl_y,
            rect.width > 0 ? rect.width : 0,
            rect.height > 0 ? rect.height : 0);
}

void GraphicsEngine::PopClippingRectangle()
{
  if (clip_stack_.empty())
    return;
  clip_stack_.pop();
  if (clip_stack_.empty())
  {
    glDisable(GL_SCISSOR_TEST);
  }
  else
  {
    auto const& rect = clip_stack_.top();
    int gl_y = vp_height_ - (rect.y + rect.height);
    glScissor(rect.x, gl_y < 0 ? 0 : gl_y,
              rect.width > 0 ? rect.width : 0,
              rect.height > 0 ? rect.height : 0);
  }
}

} // namespace nux
