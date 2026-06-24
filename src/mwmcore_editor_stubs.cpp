#include "editor/editable_feature_source.hpp"
#include "editor/osm_editor.hpp"

#include <type_traits>

FeatureStatus EditableFeatureSource::GetFeatureStatus(uint32_t) const
{
  return FeatureStatus::Untouched;
}

std::unique_ptr<FeatureType> EditableFeatureSource::GetModifiedFeature(uint32_t) const
{
  return {};
}

void EditableFeatureSource::ForEachAdditionalFeature(m2::RectD const &, int,
                                                     std::function<void(uint32_t)> const &) const
{}

namespace osm
{
Editor & Editor::Instance()
{
  static std::aligned_storage_t<sizeof(Editor), alignof(Editor)> storage;
  return *reinterpret_cast<Editor *>(&storage);
}

void Editor::SetDefaultStorage() {}
void Editor::LoadEdits() {}
void Editor::ClearAllLocalEdits() {}
void Editor::OnMapRegistered(platform::LocalCountryFile const &) {}

FeatureStatus Editor::GetFeatureStatus(MwmId const &, uint32_t) const
{
  return FeatureStatus::Untouched;
}

FeatureStatus Editor::GetFeatureStatus(FeatureID const &) const
{
  return FeatureStatus::Untouched;
}

bool Editor::AreSomeFeatureChangesUploaded(MwmId const &, uint32_t) const
{
  return false;
}

void Editor::DeleteFeature(FeatureID const &) {}

std::optional<osm::EditableMapObject> Editor::GetEditedFeature(FeatureID const &) const
{
  return std::nullopt;
}

std::optional<osm::EditJournal> Editor::GetEditedFeatureJournal(FeatureID const &) const
{
  return std::nullopt;
}

bool Editor::GetEditedFeatureStreet(FeatureID const &, std::string &) const
{
  return false;
}

std::vector<uint32_t> Editor::GetFeaturesByStatus(MwmId const &, FeatureStatus) const
{
  return {};
}

Editor::SaveResult Editor::SaveEditedFeature(EditableMapObject const &)
{
  return SaveResult::NothingWasChanged;
}

bool Editor::RollBackChanges(FeatureID const &)
{
  return true;
}

EditableProperties Editor::GetEditableProperties(FeatureType &) const
{
  return {};
}

bool Editor::HaveMapEditsOrNotesToUpload() const
{
  return false;
}

bool Editor::HaveMapEditsToUpload(MwmId const &) const
{
  return false;
}

void Editor::UploadChanges(std::string const &, ChangesetTags, FinishUploadCallback callback)
{
  if (callback)
    callback(UploadResult::NothingToUpload);
}

NewFeatureCategories Editor::GetNewFeatureCategories() const
{
  return {};
}

bool Editor::CreatePoint(uint32_t, m2::PointD const &, MwmId const &, EditableMapObject &) const
{
  return false;
}

void Editor::CreateNote(ms::LatLon const &, FeatureID const &, feature::TypesHolder const &, std::string_view,
                        NoteProblemType, std::string_view)
{}

Editor::Stats Editor::GetStats() const
{
  return {};
}

void Editor::CreateStandaloneNote(ms::LatLon const &, std::string const &) {}

bool Editor::IsCreatedFeature(FeatureID const &)
{
  return false;
}

std::string DebugPrint(Editor::SaveResult saveResult)
{
  switch (saveResult)
  {
  case Editor::SaveResult::NothingWasChanged: return "NothingWasChanged";
  case Editor::SaveResult::SavedSuccessfully: return "SavedSuccessfully";
  case Editor::SaveResult::NoFreeSpaceError: return "NoFreeSpaceError";
  case Editor::SaveResult::NoUnderlyingMapError: return "NoUnderlyingMapError";
  case Editor::SaveResult::SavingError: return "SavingError";
  }
  return "Unknown";
}
}  // namespace osm
