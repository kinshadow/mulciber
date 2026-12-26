#ifndef MULCIBER_PLUGINS_ASSIMP_ASSIMP_FILES_H_
#define MULCIBER_PLUGINS_ASSIMP_ASSIMP_FILES_H_

#include <assimp/IOSystem.hpp>
#include <string>
#include <string_view>

#include "mulciber_plugin.hpp"

namespace mulciber_plugins {

// Lets Assimp read the file of a job, and those beside it, only through the app.
class AssimpFiles : public Assimp::IOSystem {
 public:
  // Assimp knows the file of the job by `name`.
  AssimpFiles(const mulciber_sdk::Job& job, std::string name);

  bool Exists(const char* name) const override;
  char getOsSeparator() const override { return '/'; }
  Assimp::IOStream* Open(const char* name, const char* mode) override;
  void Close(Assimp::IOStream* file) override;

 private:
  bool ReadNeighbor(std::string_view name, std::string& contents) const;

  const mulciber_sdk::Job& job_;
  std::string name_;
};

}  // namespace mulciber_plugins

#endif  // MULCIBER_PLUGINS_ASSIMP_ASSIMP_FILES_H_
