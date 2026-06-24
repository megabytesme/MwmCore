#include "storage/country_info_getter.hpp"

#include "storage/storage_defines.hpp"

namespace storage
{
namespace
{
class EmptyCountryInfoGetter final : public CountryInfoGetter
{
public:
  void GetMatchedRegions(std::string const &, RegionIdVec &) const override {}

private:
  void ClearCachesImpl() const override {}
  bool BelongsToRegion(m2::PointD const &, size_t) const override { return false; }
  bool IsIntersectedByRegion(m2::RectD const &, size_t) const override { return false; }
  bool IsCloseEnough(size_t, m2::PointD const &, double) const override { return false; }
};
}  // namespace

CountryId CountryInfoGetterBase::GetRegionCountryId(m2::PointD const &) const
{
  return kInvalidCountryId;
}

bool CountryInfoGetterBase::BelongsToAnyRegion(m2::PointD const &, RegionIdVec const &) const
{
  return false;
}

bool CountryInfoGetterBase::BelongsToAnyRegion(CountryId const &, RegionIdVec const &) const
{
  return false;
}

CountryInfoGetterBase::RegionId CountryInfoGetterBase::FindFirstCountry(m2::PointD const &) const
{
  return static_cast<RegionId>(-1);
}

std::vector<CountryId> CountryInfoGetter::GetRegionsCountryIdByRect(m2::RectD const &, bool) const
{
  return {};
}

void CountryInfoGetter::GetRegionsCountryId(m2::PointD const &, CountriesVec & closestCountryIds,
                                            double) const
{
  closestCountryIds.clear();
}

void CountryInfoGetter::GetRegionInfo(m2::PointD const &, CountryInfo &) const {}

void CountryInfoGetter::GetRegionInfo(CountryId const &, CountryInfo &) const {}

void CountryInfoGetter::CalcUSALimitRect(m2::RectD rects[3]) const
{
  rects[0] = {};
  rects[1] = {};
  rects[2] = {};
}

m2::RectD CountryInfoGetter::CalcLimitRect(std::string const &) const
{
  return {};
}

m2::RectD CountryInfoGetter::GetLimitRectForLeaf(CountryId const &) const
{
  return {};
}

void CountryInfoGetter::GetMatchedRegions(std::string const &, RegionIdVec &) const {}

void CountryInfoGetter::SetAffiliations(Affiliations const *) {}

std::unique_ptr<CountryInfoReader> CountryInfoReader::CreateCountryInfoReader(Platform const &)
{
  return {};
}

std::unique_ptr<CountryInfoGetter> CountryInfoReader::CreateCountryInfoGetter(Platform const &)
{
  return std::make_unique<EmptyCountryInfoGetter>();
}
}  // namespace storage
