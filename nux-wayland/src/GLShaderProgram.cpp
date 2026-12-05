#include "nux/GLShaderProgram.h"

#include <vector>

namespace nux
{

GLShaderProgram::~GLShaderProgram()
{
  Destroy();
}

GLuint GLShaderProgram::CompileShader(GLenum type, std::string const& src, std::string* error_out)
{
  GLuint shader = glCreateShader(type);
  if (shader == 0)
  {
    if (error_out)
      *error_out = "glCreateShader failed";
    return 0;
  }

  char const* c_src = src.c_str();
  GLint len = static_cast<GLint>(src.size());
  glShaderSource(shader, 1, &c_src, &len);
  glCompileShader(shader);

  GLint compiled = 0;
  glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
  if (!compiled)
  {
    GLint log_len = 0;
    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &log_len);
    std::string log(static_cast<std::size_t>(log_len > 1 ? log_len : 1), '\0');
    if (log_len > 1)
      glGetShaderInfoLog(shader, log_len, nullptr, log.data());
    if (error_out)
      *error_out = "Shader compile failed: " + log;
    glDeleteShader(shader);
    return 0;
  }
  return shader;
}

bool GLShaderProgram::CompileAndLink(std::string const& vertex_src,
                                     std::string const& fragment_src,
                                     std::string* error_out)
{
  Destroy();

  vs_ = CompileShader(GL_VERTEX_SHADER, vertex_src, error_out);
  if (!vs_)
    return false;

  fs_ = CompileShader(GL_FRAGMENT_SHADER, fragment_src, error_out);
  if (!fs_)
  {
    Destroy();
    return false;
  }

  program_ = glCreateProgram();
  if (!program_)
  {
    if (error_out)
      *error_out = "glCreateProgram failed";
    Destroy();
    return false;
  }

  glAttachShader(program_, vs_);
  glAttachShader(program_, fs_);
  glLinkProgram(program_);

  GLint linked = 0;
  glGetProgramiv(program_, GL_LINK_STATUS, &linked);
  if (!linked)
  {
    GLint log_len = 0;
    glGetProgramiv(program_, GL_INFO_LOG_LENGTH, &log_len);
    std::string log(static_cast<std::size_t>(log_len > 1 ? log_len : 1), '\0');
    if (log_len > 1)
      glGetProgramInfoLog(program_, log_len, nullptr, log.data());
    if (error_out)
      *error_out = "Program link failed: " + log;
    Destroy();
    return false;
  }

  return true;
}

void GLShaderProgram::Destroy()
{
  if (program_)
  {
    glDeleteProgram(program_);
    program_ = 0;
  }
  if (vs_)
  {
    glDeleteShader(vs_);
    vs_ = 0;
  }
  if (fs_)
  {
    glDeleteShader(fs_);
    fs_ = 0;
  }
}

void GLShaderProgram::Begin() const
{
  glUseProgram(program_);
}

void GLShaderProgram::End() const
{
  glUseProgram(0);
}

GLint GLShaderProgram::GetAttribLocation(char const* name) const
{
  return glGetAttribLocation(program_, name);
}

GLint GLShaderProgram::GetUniformLocation(char const* name) const
{
  return glGetUniformLocation(program_, name);
}

void GLShaderProgram::SetUniformMatrix4f(char const* name, float const* mat4x4) const
{
  GLint loc = GetUniformLocation(name);
  if (loc >= 0)
    glUniformMatrix4fv(loc, 1, GL_FALSE, mat4x4);
}

void GLShaderProgram::SetUniform4f(char const* name, float x, float y, float z, float w) const
{
  GLint loc = GetUniformLocation(name);
  if (loc >= 0)
    glUniform4f(loc, x, y, z, w);
}

void GLShaderProgram::SetUniform1i(char const* name, int val) const
{
  GLint loc = GetUniformLocation(name);
  if (loc >= 0)
    glUniform1i(loc, val);
}

} // namespace nux
