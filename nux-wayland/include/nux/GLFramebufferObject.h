#pragma once

#include <GLES2/gl2.h>

namespace nux
{

class GLFramebufferObject
{
public:
  GLFramebufferObject() = default;
  ~GLFramebufferObject();

  GLFramebufferObject(GLFramebufferObject const&) = delete;
  GLFramebufferObject& operator=(GLFramebufferObject const&) = delete;

  bool Create(int width, int height);
  bool Resize(int width, int height);
  void Destroy();

  void Bind();
  void Unbind();

  bool IsValid() const;
  GLuint GetFboId() const { return fbo_id_; }
  GLuint GetTextureId() const { return color_tex_; }
  int Width() const { return width_; }
  int Height() const { return height_; }

private:
  GLuint fbo_id_ = 0;
  GLuint color_tex_ = 0;
  GLint saved_fbo_id_ = 0;
  int width_ = 0;
  int height_ = 0;
  bool bound_ = false;
};

} // namespace nux
