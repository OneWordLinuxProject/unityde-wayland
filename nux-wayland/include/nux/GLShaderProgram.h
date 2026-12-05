#pragma once

#include <GLES2/gl2.h>
#include <string>

namespace nux
{

class GLShaderProgram
{
public:
  GLShaderProgram() = default;
  ~GLShaderProgram();

  GLShaderProgram(GLShaderProgram const&) = delete;
  GLShaderProgram& operator=(GLShaderProgram const&) = delete;

  bool CompileAndLink(std::string const& vertex_src,
                      std::string const& fragment_src,
                      std::string* error_out = nullptr);

  void Destroy();
  void Begin() const;
  void End() const;

  bool IsValid() const { return program_ != 0; }
  GLuint ProgramId() const { return program_; }

  GLint GetAttribLocation(char const* name) const;
  GLint GetUniformLocation(char const* name) const;

  void SetUniformMatrix4f(char const* name, float const* mat4x4) const;
  void SetUniform4f(char const* name, float x, float y, float z, float w) const;
  void SetUniform1i(char const* name, int val) const;

private:
  GLuint CompileShader(GLenum type, std::string const& src, std::string* error_out);

  GLuint program_ = 0;
  GLuint vs_ = 0;
  GLuint fs_ = 0;
};

} // namespace nux
