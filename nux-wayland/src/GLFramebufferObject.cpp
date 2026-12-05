#include "nux/GLFramebufferObject.h"

namespace nux
{

GLFramebufferObject::~GLFramebufferObject()
{
  Destroy();
}

bool GLFramebufferObject::Create(int width, int height)
{
  Destroy();
  if (width <= 0 || height <= 0)
    return false;

  width_ = width;
  height_ = height;

  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &saved_fbo_id_);

  glGenTextures(1, &color_tex_);
  glBindTexture(GL_TEXTURE_2D, color_tex_);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width_, height_, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
  glBindTexture(GL_TEXTURE_2D, 0);

  glGenFramebuffers(1, &fbo_id_);
  glBindFramebuffer(GL_FRAMEBUFFER, fbo_id_);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color_tex_, 0);

  bool valid = (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
  glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(saved_fbo_id_));

  if (!valid)
  {
    Destroy();
    return false;
  }
  return true;
}

bool GLFramebufferObject::Resize(int width, int height)
{
  if (width == width_ && height == height_ && IsValid())
    return true;
  return Create(width, height);
}

void GLFramebufferObject::Destroy()
{
  if (bound_)
    Unbind();

  if (fbo_id_)
  {
    glDeleteFramebuffers(1, &fbo_id_);
    fbo_id_ = 0;
  }
  if (color_tex_)
  {
    glDeleteTextures(1, &color_tex_);
    color_tex_ = 0;
  }
  width_ = 0;
  height_ = 0;
}

void GLFramebufferObject::Bind()
{
  if (!fbo_id_ || bound_)
    return;
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &saved_fbo_id_);
  if (static_cast<GLuint>(saved_fbo_id_) != fbo_id_)
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_id_);
  bound_ = true;
}

void GLFramebufferObject::Unbind()
{
  if (!bound_)
    return;
  if (static_cast<GLuint>(saved_fbo_id_) != fbo_id_)
    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(saved_fbo_id_));
  bound_ = false;
}

bool GLFramebufferObject::IsValid() const
{
  if (!fbo_id_)
    return false;
  GLint prev = 0;
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev);
  glBindFramebuffer(GL_FRAMEBUFFER, fbo_id_);
  GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
  glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(prev));
  return status == GL_FRAMEBUFFER_COMPLETE;
}

} // namespace nux
