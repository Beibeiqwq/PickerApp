#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>

#include <gtest/gtest.h>

#include "picker_studio/service/control_center_catalog.hpp"

namespace picker_studio
{

namespace
{

namespace fs = std::filesystem;

class TemporaryCatalogWorkspace
{
public:
  TemporaryCatalogWorkspace()
  {
    const auto suffix = std::chrono::steady_clock::now().time_since_epoch().count();
    root = fs::temp_directory_path() / ("picker_studio_catalog_" + std::to_string(suffix));
    fs::create_directories(root / "src" / "demo_pkg");
    fs::create_directories(root / "scripts");
    std::ofstream(root / "src" / "demo_pkg" / "package.xml") <<
      "<package format=\"3\"><name>demo_pkg</name></package>\n";
    std::ofstream(root / "scripts" / "safe.sh") << "#!/bin/sh\n";
  }

  ~TemporaryCatalogWorkspace()
  {
    std::error_code error;
    fs::remove_all(root, error);
  }

  fs::path writeManifest(const std::string & contents, const fs::perms permissions =
    fs::perms::owner_read | fs::perms::owner_write)
  {
    const auto manifest = root / "control_center.yaml";
    std::ofstream(manifest) << contents;
    std::error_code error;
    fs::permissions(manifest, permissions, fs::perm_options::replace, error);
    EXPECT_FALSE(error) << error.message();
    return manifest;
  }

  fs::path root;
};

const char * safeEntryManifest()
{
  return R"yaml(entries:
  - id: safe_script
    title: Safe script
    category: test
    kind: script
    script: scripts/safe.sh
    arguments: []
profiles: []
)yaml";
}

}  // namespace

TEST(ControlCenterCatalog, LoadsManifestAndCoversProjectEntrypoints)
{
  const auto workspace = ControlCenterCatalogLoader::defaultWorkspaceRoot();
  ControlCenterCatalogLoader loader(workspace);
  ControlCenterCatalog catalog;
  std::string error;
  ASSERT_TRUE(loader.load(
    workspace + "/src/picker_studio/picker_studio_core/config/control_center.yaml", catalog, error)) << error;
  EXPECT_GT(catalog.entries.size(), 70U);
  EXPECT_FALSE(catalog.profiles.empty());
  const auto missing = loader.validateCoverage(catalog);
  for (const auto & item : missing) ADD_FAILURE() << item;
}

TEST(ControlCenterCatalog, ProvidesBuildEntryForEveryDiscoveredPackage)
{
  const auto workspace = ControlCenterCatalogLoader::defaultWorkspaceRoot();
  ControlCenterCatalogLoader loader(workspace);
  ControlCenterCatalog catalog;
  std::string error;
  ASSERT_TRUE(loader.load(
    workspace + "/src/picker_studio/picker_studio_core/config/control_center.yaml", catalog, error)) << error;
  const auto build_count = std::count_if(catalog.entries.begin(), catalog.entries.end(),
    [](const auto & entry) {return entry.kind == ControlEntryKind::PackageBuild;});
  EXPECT_GT(build_count, 0U);
  EXPECT_TRUE(loader.validateCoverage(catalog).empty());
}

TEST(ControlCenterCatalog, DangerousToolsAreDisabled)
{
  const auto workspace = ControlCenterCatalogLoader::defaultWorkspaceRoot();
  ControlCenterCatalogLoader loader(workspace);
  ControlCenterCatalog catalog;
  std::string error;
  ASSERT_TRUE(loader.load(
    workspace + "/src/picker_studio/picker_studio_core/config/control_center.yaml", catalog, error)) << error;
  for (const auto & id : {"add_swap", "malware_cleanup"}) {
    const auto found = std::find_if(catalog.entries.begin(), catalog.entries.end(),
      [id](const auto & entry) {return entry.id == id;});
    ASSERT_NE(found, catalog.entries.end());
    EXPECT_FALSE(found->enabled);
    EXPECT_EQ(found->risk, ControlRisk::Disabled);
  }
}

TEST(ControlCenterCatalog, RejectsLegacyCommandField)
{
  TemporaryCatalogWorkspace workspace;
  const auto manifest = workspace.writeManifest(R"yaml(entries:
  - id: unsafe
    title: Unsafe
    category: test
    kind: script
    script: scripts/safe.sh
    command: "touch /tmp/picker_studio_command_injection"
profiles: []
)yaml");
  ControlCenterCatalogLoader loader(workspace.root.string());
  ControlCenterCatalog catalog;
  std::string error;
  EXPECT_FALSE(loader.load(manifest.string(), catalog, error));
  EXPECT_NE(error.find("command"), std::string::npos);
}

TEST(ControlCenterCatalog, RejectsScriptPathTraversal)
{
  TemporaryCatalogWorkspace workspace;
  const auto manifest = workspace.writeManifest(R"yaml(entries:
  - id: traversal
    title: Traversal
    category: test
    kind: script
    script: ../outside.sh
profiles: []
)yaml");
  ControlCenterCatalogLoader loader(workspace.root.string());
  ControlCenterCatalog catalog;
  std::string error;
  EXPECT_FALSE(loader.load(manifest.string(), catalog, error));
  EXPECT_NE(error.find("脚本路径"), std::string::npos);
}

TEST(ControlCenterCatalog, RejectsWorkspaceScriptOutsideWhitelist)
{
  TemporaryCatalogWorkspace workspace;
  const auto manifest = workspace.writeManifest(safeEntryManifest());
  ControlCenterCatalogLoader loader(workspace.root.string());
  ControlCenterCatalog catalog;
  std::string error;
  EXPECT_FALSE(loader.load(manifest.string(), catalog, error));
  EXPECT_NE(error.find("固定白名单"), std::string::npos);
}

TEST(ControlCenterCatalog, RejectsManifestWithGroupPermissions)
{
  TemporaryCatalogWorkspace workspace;
  const auto manifest = workspace.writeManifest(safeEntryManifest(),
    fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read);
  ControlCenterCatalogLoader loader(workspace.root.string());
  ControlCenterCatalog catalog;
  std::string error;
  EXPECT_FALSE(loader.load(manifest.string(), catalog, error));
  EXPECT_NE(error.find("普通文件"), std::string::npos);
}

}  // namespace picker_studio
