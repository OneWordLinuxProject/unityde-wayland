#pragma once

#include <GLES2/gl2.h>
#include <stack>
#include <string>

#include "Color.h"
#include "GLShaderProgram.h"
#include "Geometry.h"

namespace nux
{

class GraphicsEngine
{
public:
  GraphicsEngine() = default;
  ~GraphicsEngine() = default;

  bool Initialize(int viewport_width, int viewport_height, std::string* error_out = nullptr);
  void Shutdown();

  void SetViewport(int width, int height);
  Size GetViewportSize() const { return Size(vp_width_, vp_height_); }

  void BeginFrame(Color const& clear_color = color::Transparent);
  void EndFrame();

  void Paint2DQuadColor(Geometry const& geo, Color const& color);
  void Paint2DQuadTexture(Geometry const& geo, GLuint texture_id, float alpha = 1.0f);

  void PushClippingRectangle(Geometry const& rect);
  void PopClippingRectangle();

  bool ShadersReady() const { return solid_shader_.IsValid() && tex_shader_.IsValid(); }

private:
  void BuildOrthoMatrix(float out[16], float left, float right, float bottom, float top) const;

  GLShaderProgram solid_shader_;
  GLShaderProgram tex_shader_;
  GLuint quad_vbo_ = 0;

  int vp_width_ = 1;
  int vp_height_ = 1;
  float ortho_[16]{};

  std::stack<Geometry> clip_stack_;
};

} // namespace nux
