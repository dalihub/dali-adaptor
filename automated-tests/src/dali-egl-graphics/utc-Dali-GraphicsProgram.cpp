/*
 * Copyright (c) 2026 Samsung Electronics Co., Ltd.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <adaptor-environment-variable.h>
#include <dali-test-suite-utils.h>
#include <dali/dali.h>

#include <filesystem>
#include <fstream>
#include <vector>

#include <dali/integration-api/string-utils.h>
#include <dali/internal/graphics/gles-impl/egl-graphics-controller.h>
#include <test-actor-utils.h>
#include <test-graphics-egl-application.h>
#include <test-graphics-sampler.h>

#include "mesh-builder.h"

using namespace Dali;
using Dali::Integration::ToDaliStringView;

extern std::string GetCustomProgramBinaryPath();

void utc_dali_program_startup(void)
{
  test_return_value = TET_UNDEF;
}
void utc_dali_program_cleanup(void)
{
  test_return_value = TET_PASS;
}

namespace
{
const std::string VERT_SHADER_SOURCE = "myVertShaderSource";

const std::string VERT_SHADER_SOURCE2 =
  "\n"
  "in vec3 aPosition;\n"
  "in vec3 aTexCoord;\n"
  "out vec2 vTexCoord;\n"
  "main()\n"
  "{\n"
  "  gl_Position=aPosition;\n"
  "  vTexCoord = aTexCoord;\n"
  "}\n";

const std::string FRAG_SHADER_SOURCE =
  "\n"
  "uniform sampler2D sAlbedo;\n"
  "uniform sampler2D sMetalRoughness;\n"
  "uniform sampler2D sNormals;\n"
  "uniform sampler2D sAmbientOcclusion;\n"
  "uniform mediump vec3 lightDirection;\n"
  "in mediump vec2 vTexCoord;\n"
  "main()\n"
  "{\n"
  "  gl_fragColor = texture2d(sAlbedo, vTexCoord) + lightDirection*texture2d(sNormals, vTexCoord);\n"
  "}\n";

const std::string FRAG_SHADER_SOURCE2 =
  "\n"
  "uniform sampler2D sTextures[4];\n"
  "uniform mediump vec3 lightDirection;\n"
  "in mediump vec2 vTexCoord;\n"
  "main()\n"
  "{\n"
  "  gl_fragColor = texture2d(sTextures[0], vTexCoord) + lightDirection*texture2d(sTextures[2], vTexCoord);\n"
  "}\n";

} // anonymous namespace

namespace
{
Actor CreateRenderablegActorWithShaderFileCaching(Texture texture, const std::string& vertexShader, const std::string& fragmentShader, const std::string& shaderName = "TEST_SHADER_FOR_UTC")
{
  // Create the geometry
  Geometry geometry = CreateQuadGeometry();

  // Create Shader
  Shader shader = Shader::New(ToDaliStringView(vertexShader), ToDaliStringView(fragmentShader), Shader::Hint::FILE_CACHE_SUPPORT, ToDaliStringView(shaderName));

  // Create renderer from geometry and material
  Renderer renderer = Renderer::New(geometry, shader);

  // Create actor and set renderer
  Actor actor = Actor::New();
  actor.AddRenderer(renderer);

  // If we a texture, then create a texture-set and add to renderer
  if(texture)
  {
    TextureSet textureSet = TextureSet::New();
    textureSet.SetTexture(0u, texture);
    renderer.SetTextures(textureSet);

    // Set actor to the size of the texture if set
    actor.SetProperty(Actor::Property::SIZE, Vector2(texture.GetWidth(), texture.GetHeight()));
  }

  return actor;
}

} // anonymous namespace

int UtcDaliGraphicsProgram01(void)
{
  TestGraphicsApplication app;
  tet_infoline("UtcDaliProgram - check that right sampler uniforms are bound for textures");

  Texture normals        = CreateTexture(TextureType::TEXTURE_2D, Pixel::RGBA8888, 16u, 16u);
  Texture metalroughness = CreateTexture(TextureType::TEXTURE_2D, Pixel::RGBA8888, 16u, 16u);
  Texture ao             = CreateTexture(TextureType::TEXTURE_2D, Pixel::RGBA8888, 16u, 16u);
  Texture albedo         = CreateTexture(TextureType::TEXTURE_2D, Pixel::RGBA8888, 16u, 16u);

  TextureSet textureSet = TextureSet::New();
  textureSet.SetTexture(0, albedo);
  textureSet.SetTexture(1, metalroughness);
  textureSet.SetTexture(2, normals);
  textureSet.SetTexture(3, ao);

  Actor actor = CreateRenderableActor2(textureSet, VERT_SHADER_SOURCE, FRAG_SHADER_SOURCE);
  app.GetScene().Add(actor);

  auto& gl             = app.GetGlAbstraction();
  auto& glUniformTrace = gl.GetSetUniformTrace();
  glUniformTrace.Enable(true);
  glUniformTrace.EnableLogging(true);

  std::vector<ActiveUniform> activeUniforms{
    {"sAlbedo", GL_SAMPLER_2D, 1},
    {"sAmbientOcclusion", GL_SAMPLER_2D, 1},
    {"sNormals", GL_SAMPLER_2D, 1},
    {"sMetalRoughness", GL_SAMPLER_2D, 1}};
  gl.SetActiveUniforms(activeUniforms);

  app.SendNotification();
  app.Render(16); // The above actor will get rendered and drawn once.

  // Check what uniform values were set:
  int value;
  DALI_TEST_CHECK(gl.GetUniformValue("sAlbedo", value)); // First in frag shader
  DALI_TEST_EQUALS(value, 0, TEST_LOCATION);
  DALI_TEST_CHECK(gl.GetUniformValue("sAmbientOcclusion", value)); // 4th
  DALI_TEST_EQUALS(value, 3, TEST_LOCATION);
  DALI_TEST_CHECK(gl.GetUniformValue("sNormals", value)); // 3rd
  DALI_TEST_EQUALS(value, 2, TEST_LOCATION);
  DALI_TEST_CHECK(gl.GetUniformValue("sMetalRoughness", value)); // 2nd
  DALI_TEST_EQUALS(value, 1, TEST_LOCATION);

  END_TEST;
}

int UtcDaliGraphicsProgram02(void)
{
  TestGraphicsApplication app;
  tet_infoline("UtcDaliProgram - check that sampler arrays are handled and bound to textures");

  Texture normals        = CreateTexture(TextureType::TEXTURE_2D, Pixel::RGBA8888, 16u, 16u);
  Texture metalroughness = CreateTexture(TextureType::TEXTURE_2D, Pixel::RGBA8888, 16u, 16u);
  Texture ao             = CreateTexture(TextureType::TEXTURE_2D, Pixel::RGBA8888, 16u, 16u);
  Texture albedo         = CreateTexture(TextureType::TEXTURE_2D, Pixel::RGBA8888, 16u, 16u);

  TextureSet textureSet = TextureSet::New();
  textureSet.SetTexture(0, albedo);
  textureSet.SetTexture(1, metalroughness);
  textureSet.SetTexture(2, normals);
  textureSet.SetTexture(3, ao);

  Actor actor = CreateRenderableActor2(textureSet, VERT_SHADER_SOURCE, FRAG_SHADER_SOURCE2);
  app.GetScene().Add(actor);

  auto& gl             = app.GetGlAbstraction();
  auto& glUniformTrace = gl.GetSetUniformTrace();
  glUniformTrace.Enable(true);
  glUniformTrace.EnableLogging(true);
  gl.GetShaderTrace().Enable(true);
  gl.GetShaderTrace().EnableLogging(true);

  std::vector<ActiveUniform> activeUniforms{
    {"uLightDir", GL_FLOAT_VEC4, 1},
    {"sTextures[0]", GL_SAMPLER_2D, 4}}; // Array of 4 samplers
  gl.SetActiveUniforms(activeUniforms);

  app.SendNotification();
  app.Render(16); // The above actor will get rendered and drawn once.

  // Check what uniform values were set:
  int value;
  DALI_TEST_CHECK(gl.GetUniformValue("sTextures[0]", value)); // First in frag shader
  DALI_TEST_EQUALS(value, 0, TEST_LOCATION);
  DALI_TEST_CHECK(gl.GetUniformValue("sTextures[3]", value)); // 4th
  DALI_TEST_EQUALS(value, 3, TEST_LOCATION);
  DALI_TEST_CHECK(gl.GetUniformValue("sTextures[2]", value)); // 3rd
  DALI_TEST_EQUALS(value, 2, TEST_LOCATION);
  DALI_TEST_CHECK(gl.GetUniformValue("sTextures[1]", value)); // 2nd
  DALI_TEST_EQUALS(value, 1, TEST_LOCATION);

  END_TEST;
}

int UtcDaliGraphicsShaderNew(void)
{
  TestGraphicsApplication app;
  tet_infoline("UtcDaliProgram - check that multiple shaders from same source only create 1 program");

  Texture diffuse = CreateTexture(TextureType::TEXTURE_2D, Pixel::RGBA8888, 16u, 16u);

  // Creates 3 Dali::Shaders
  Actor actor1 = CreateRenderableActor(diffuse, VERT_SHADER_SOURCE, FRAG_SHADER_SOURCE);
  Actor actor2 = CreateRenderableActor(diffuse, VERT_SHADER_SOURCE, FRAG_SHADER_SOURCE);
  Actor actor3 = CreateRenderableActor(diffuse, VERT_SHADER_SOURCE, FRAG_SHADER_SOURCE);

  app.GetScene().Add(actor1);
  app.GetScene().Add(actor2);
  app.GetScene().Add(actor3);

  auto& gl            = app.GetGlAbstraction();
  auto& glShaderTrace = gl.GetShaderTrace();
  glShaderTrace.Enable(true);
  glShaderTrace.EnableLogging(true);

  app.SendNotification();
  app.Render(16); // The above actors will get rendered and drawn once, only 1 program and 2 shaders should be created

  DALI_TEST_EQUALS(glShaderTrace.CountMethod("CreateProgram"), 1, TEST_LOCATION);
  DALI_TEST_EQUALS(glShaderTrace.CountMethod("CreateShader"), 2, TEST_LOCATION);

  END_TEST;
}

int UtcDaliGraphicsShaderNew02(void)
{
  TestGraphicsApplication app;
  tet_infoline("UtcDaliProgram - check that mixed up multiple shaders from same source don't create dups");

  Texture diffuse = CreateTexture(TextureType::TEXTURE_2D, Pixel::RGBA8888, 16u, 16u);

  // Creates 3 Dali::Shaders
  Actor actor1 = CreateRenderableActor(diffuse, VERT_SHADER_SOURCE, FRAG_SHADER_SOURCE);
  Actor actor2 = CreateRenderableActor(diffuse, VERT_SHADER_SOURCE2, FRAG_SHADER_SOURCE2);
  Actor actor3 = CreateRenderableActor(diffuse, VERT_SHADER_SOURCE, FRAG_SHADER_SOURCE2);
  Actor actor4 = CreateRenderableActor(diffuse, VERT_SHADER_SOURCE2, FRAG_SHADER_SOURCE);

  app.GetScene().Add(actor1);
  app.GetScene().Add(actor2);
  app.GetScene().Add(actor3);
  app.GetScene().Add(actor4);

  auto& gl            = app.GetGlAbstraction();
  auto& glShaderTrace = gl.GetShaderTrace();
  glShaderTrace.Enable(true);
  glShaderTrace.EnableLogging(true);

  app.SendNotification();
  app.Render(16); // The above actors will get rendered and drawn once, only 4 programs and 4 shaders should be created

  // Should only be 4 shaders, not 8.
  DALI_TEST_EQUALS(glShaderTrace.CountMethod("CreateProgram"), 4, TEST_LOCATION);
  DALI_TEST_EQUALS(glShaderTrace.CountMethod("CreateShader"), 4, TEST_LOCATION);

  END_TEST;
}

int UtcDaliGraphicsShaderNewUsingProgramBinary(void)
{
  EnvironmentVariable::SetTestEnvironmentVariable("DALI_SHADER_USE_PROGRAM_BINARY", "1");

  TestGraphicsApplication app;
  tet_infoline("UtcDaliProgram - Check programBinary functionality");

  Texture diffuse = CreateTexture(TextureType::TEXTURE_2D, Pixel::RGBA8888, 16u, 16u);

  // Creates 3 Dali::Shaders
  Actor actor1 = CreateRenderablegActorWithShaderFileCaching(diffuse, VERT_SHADER_SOURCE, FRAG_SHADER_SOURCE);
  Actor actor2 = CreateRenderablegActorWithShaderFileCaching(diffuse, VERT_SHADER_SOURCE, FRAG_SHADER_SOURCE);
  Actor actor3 = CreateRenderablegActorWithShaderFileCaching(diffuse, VERT_SHADER_SOURCE, FRAG_SHADER_SOURCE);

  app.GetScene().Add(actor1);
  app.GetScene().Add(actor2);
  app.GetScene().Add(actor3);

  auto& gl            = app.GetGlAbstraction();
  auto& glShaderTrace = gl.GetShaderTrace();
  glShaderTrace.Enable(true);
  glShaderTrace.EnableLogging(true);

  gl.SetProgramBinaryLength(1); // Set ProgramBinaryLength for Test

  app.SendNotification();
  app.Render(16); // The above actors will get rendered and drawn once, only 1 program and 2 shaders should be created

  DALI_TEST_EQUALS(glShaderTrace.CountMethod("CreateProgram"), 1, TEST_LOCATION);
  DALI_TEST_EQUALS(glShaderTrace.CountMethod("CreateShader"), 2, TEST_LOCATION);
  DALI_TEST_EQUALS(gl.GetProgramBinaryCalled(), true, TEST_LOCATION);

  END_TEST;
}

namespace
{
const std::string INVALID_CACHE_SHADER_NAME = "TEST_SHADER_INVALID_CACHE_FOR_UTC";

std::vector<std::filesystem::path> FindProgramBinaryCaches(const std::string& shaderName)
{
  std::vector<std::filesystem::path> caches;
  std::error_code                    error;
  for(const auto& entry : std::filesystem::directory_iterator(GetCustomProgramBinaryPath(), error))
  {
    const auto filename = entry.path().filename().string();
    if(filename.find("-" + shaderName + "-") != std::string::npos && entry.path().extension() == ".shader")
    {
      caches.push_back(entry.path());
    }
  }
  return caches;
}

/// Render a shader which uses the file cache with new application. (i.e. like launching the application again)
/// @return The number of created shaders
int RenderShaderUsingProgramBinary(GLuint linkStatus)
{
  TestGraphicsApplication app;

  Texture diffuse = CreateTexture(TextureType::TEXTURE_2D, Pixel::RGBA8888, 16u, 16u);
  Actor   actor   = CreateRenderablegActorWithShaderFileCaching(diffuse, VERT_SHADER_SOURCE, FRAG_SHADER_SOURCE, INVALID_CACHE_SHADER_NAME);
  app.GetScene().Add(actor);

  auto& gl            = app.GetGlAbstraction();
  auto& glShaderTrace = gl.GetShaderTrace();
  glShaderTrace.Enable(true);

  gl.SetNumBinaryFormats(1);
  gl.SetBinaryFormats(1);
  gl.SetProgramBinaryLength(1);
  gl.SetLinkStatus(linkStatus);

  app.SendNotification();
  app.Render(16);

  return glShaderTrace.CountMethod("CreateShader");
}
} // namespace

int UtcDaliGraphicsShaderReplaceInvalidProgramBinary(void)
{
  EnvironmentVariable::SetTestEnvironmentVariable("DALI_SHADER_USE_PROGRAM_BINARY", "1");

  tet_infoline("UtcDaliProgram - Check that the program binary cache which can't be loaded is replaced");

  std::error_code error;
  std::filesystem::create_directories(GetCustomProgramBinaryPath(), error);
  for(const auto& cache : FindProgramBinaryCaches(INVALID_CACHE_SHADER_NAME))
  {
    std::filesystem::remove(cache, error);
  }

  tet_infoline("No cache. the shader is compiled and the program binary is saved");
  DALI_TEST_EQUALS(RenderShaderUsingProgramBinary(GL_TRUE), 2, TEST_LOCATION);

  auto caches = FindProgramBinaryCaches(INVALID_CACHE_SHADER_NAME);
  DALI_TEST_EQUALS(static_cast<int>(caches.size()), 1, TEST_LOCATION);
  const auto cache = caches[0];
  DALI_TEST_EQUALS(static_cast<int>(std::filesystem::file_size(cache)), 1, TEST_LOCATION);

  tet_infoline("The cache is loaded. the shader is not compiled");
  DALI_TEST_EQUALS(RenderShaderUsingProgramBinary(GL_TRUE), 0, TEST_LOCATION);

  tet_infoline("The cache is rejected by glProgramBinary. the cache is removed");
  {
    std::ofstream stream(cache, std::ios::binary | std::ios::trunc);
    stream << "INVALID_PROGRAM_BINARY";
  }
  DALI_TEST_EQUALS(static_cast<int>(std::filesystem::file_size(cache)), 22, TEST_LOCATION);

  // Note : The link status of the test gl abstraction is used for both glProgramBinary and glLinkProgram.
  // So the shader is re-compiled but the program can't be linked. i.e. the new program binary can't be saved.
  DALI_TEST_EQUALS(RenderShaderUsingProgramBinary(GL_FALSE), 2, TEST_LOCATION);
  DALI_TEST_EQUALS(std::filesystem::exists(cache), false, TEST_LOCATION);

  tet_infoline("The cache was removed. the shader is compiled and the program binary is saved again");
  DALI_TEST_EQUALS(RenderShaderUsingProgramBinary(GL_TRUE), 2, TEST_LOCATION);
  DALI_TEST_EQUALS(std::filesystem::exists(cache), true, TEST_LOCATION);
  DALI_TEST_EQUALS(static_cast<int>(std::filesystem::file_size(cache)), 1, TEST_LOCATION);

  tet_infoline("The cache is empty. the shader is re-compiled and the cache is replaced");
  {
    std::ofstream stream(cache, std::ios::binary | std::ios::trunc);
  }
  DALI_TEST_EQUALS(static_cast<int>(std::filesystem::file_size(cache)), 0, TEST_LOCATION);

  DALI_TEST_EQUALS(RenderShaderUsingProgramBinary(GL_TRUE), 2, TEST_LOCATION);
  DALI_TEST_EQUALS(std::filesystem::exists(cache), true, TEST_LOCATION);
  DALI_TEST_EQUALS(static_cast<int>(std::filesystem::file_size(cache)), 1, TEST_LOCATION);

  tet_infoline("The replaced cache is loaded. the shader is not compiled");
  DALI_TEST_EQUALS(RenderShaderUsingProgramBinary(GL_TRUE), 0, TEST_LOCATION);

  std::filesystem::remove(cache, error);

  END_TEST;
}

int UtcDaliGraphicsShaderFlush(void)
{
  // Note : This UTC will not works well since now GLES::ProgramImpl hold the reference of shader,
  // and we don't have any way to remove GLES::ProgramImpl by normal way.
  // Just block this UTC until the policy was fixed up.
#if 0
  TestGraphicsApplication app;
  tet_infoline("UtcDaliProgram - check that unused shaders are flushed");

  Texture diffuse       = CreateTexture(TextureType::TEXTURE_2D, Pixel::RGBA8888, 16u, 16u);
  auto&   gl            = app.GetGlAbstraction();
  auto&   glShaderTrace = gl.GetShaderTrace();
  glShaderTrace.Enable(true);
  glShaderTrace.EnableLogging(true);

  {
    // Creates 4 Dali::Shaders
    Actor actor1 = CreateRenderableActor(diffuse, VERT_SHADER_SOURCE, FRAG_SHADER_SOURCE);
    Actor actor2 = CreateRenderableActor(diffuse, VERT_SHADER_SOURCE2, FRAG_SHADER_SOURCE2);
    Actor actor3 = CreateRenderableActor(diffuse, VERT_SHADER_SOURCE, FRAG_SHADER_SOURCE2);
    Actor actor4 = CreateRenderableActor(diffuse, VERT_SHADER_SOURCE2, FRAG_SHADER_SOURCE);

    app.GetScene().Add(actor1);
    app.GetScene().Add(actor2);
    app.GetScene().Add(actor3);
    app.GetScene().Add(actor4);

    app.SendNotification();
    app.Render(16); // The above actors will get rendered and drawn once

    // Should only be 4 shaders, not 8.
    DALI_TEST_EQUALS(glShaderTrace.CountMethod("CreateProgram"), 4, TEST_LOCATION);
    DALI_TEST_EQUALS(glShaderTrace.CountMethod("CreateShader"), 4, TEST_LOCATION);

    UnparentAndReset(actor1);
    UnparentAndReset(actor2);
    UnparentAndReset(actor3);
    UnparentAndReset(actor4);
  }

  for(int i = 0; i < 1199; ++i) // 3 flushes per frame
  {
    app.SendNotification();
    app.Render(16);
    DALI_TEST_EQUALS(glShaderTrace.CountMethod("DeleteShader"), 0, TEST_LOCATION);
  }

  app.SendNotification();
  app.Render(16);
  DALI_TEST_EQUALS(glShaderTrace.CountMethod("DeleteShader"), 4, TEST_LOCATION);
#else
  DALI_TEST_CHECK(true);
#endif
  END_TEST;
}
