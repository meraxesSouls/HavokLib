/*  Havok Format Unit Tests for Animated Reference Frame
    Copyright(C) 2020-2022 Lukas Cone

    This program is free software : you can redistribute it and / or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.If not, see <https://www.gnu.org/licenses/>.
*/

#pragma once
#include "internal/hka_animatedreferenceframe.hpp"
#include "test_common.inl"
#include <cmath>

int test_defaultmotion(pugi::xml_node nde, IhkVirtualClass *hkNode) {
  TEST_CHECK(hkNode);
  auto defan = static_cast<const hkaAnimatedReferenceFrameInternalInterface *>(
      checked_deref_cast<const hkaAnimatedReferenceFrame>(hkNode));
  TEST_CHECK(defan);

  TEST_EQUAL(defan->GetType(), hkaAnimatedReferenceFrameType::UNKNOWN);

  auto xmUp = nde.find_child_by_attribute("name", "up");
  TEST_NOT_CHECK(xmUp.empty());
  std::string_view xmUpData = xmUp.text().as_string();

  xmUpData.remove_prefix(xmUpData.find_first_of('(') + 1);

  const auto hkUp = defan->GetUp();

  TEST_NOT_CHECK(GetNumber(hkUp.X, xmUpData));
  TEST_NOT_CHECK(GetNumber(hkUp.Y, xmUpData));
  TEST_NOT_CHECK(GetNumber(hkUp.Z, xmUpData));
  TEST_NOT_CHECK(GetNumber(hkUp.W, xmUpData));

  auto xmForward = nde.find_child_by_attribute("name", "forward");
  TEST_NOT_CHECK(xmForward.empty());
  std::string_view xmFwdData = xmForward.text().as_string();

  xmFwdData.remove_prefix(xmFwdData.find_first_of('(') + 1);

  const auto hkFwd = defan->GetForward();

  TEST_NOT_CHECK(GetNumber(hkFwd.X, xmFwdData));
  TEST_NOT_CHECK(GetNumber(hkFwd.Y, xmFwdData));
  TEST_NOT_CHECK(GetNumber(hkFwd.Z, xmFwdData));
  TEST_NOT_CHECK(GetNumber(hkFwd.W, xmFwdData));

  auto xmDuration = nde.find_child_by_attribute("name", "duration");
  TEST_NOT_CHECK(xmDuration.empty());
  TEST_EQUAL(defan->GetDuration(), xmDuration.text().as_float());

  auto xmData = nde.find_child_by_attribute("name", "referenceFrameSamples");
  TEST_NOT_CHECK(xmDuration.empty());
  const size_t numFrames = defan->GetNumFrames();
  TEST_EQUAL(numFrames, xmData.attribute("numelements").as_int());

  std::string_view xmFrames = xmData.text().as_string();

  for (size_t f = 0; f < numFrames; f++) {
    xmFrames.remove_prefix(xmFrames.find_first_of('(') + 1);
    auto hkFrame = defan->GetRefFrame(f);

    TEST_NOT_CHECK(GetNumber(hkFrame.X, xmFrames));
    TEST_NOT_CHECK(GetNumber(hkFrame.Y, xmFrames));
    TEST_NOT_CHECK(GetNumber(hkFrame.Z, xmFrames));
    TEST_NOT_CHECK(GetNumber(hkFrame.W, xmFrames));
  }

  return 0;
}

// Samples are spread evenly over [0, duration], first and last included.
// Sampling at the time of sample f must return sample f. With a truncated
// frame rate (29 instead of 29.99998) curves were stretched by 30/29 and the
// last sample was never reached.
int test_defaultmotion_timing(IhkVirtualClass *hkNode) {
  TEST_CHECK(hkNode);
  auto defan = static_cast<const hkaAnimatedReferenceFrameInternalInterface *>(
      checked_deref_cast<const hkaAnimatedReferenceFrame>(hkNode));
  TEST_CHECK(defan);

  const size_t numFrames = defan->GetNumFrames();
  const float duration = defan->GetDuration();
  TEST_GT(numFrames, size_t(1));
  TEST_GT(duration, 0.f);

  const float sampleStep = duration / static_cast<float>(numFrames - 1);
  const Vector4A16 up = defan->GetUp();
  constexpr float tolerance = 0.001f;

  auto PosError = [](const Vector4A16 &value, const Vector4A16 &expected) {
    return std::max({std::abs(value.X - expected.X),
                     std::abs(value.Y - expected.Y),
                     std::abs(value.Z - expected.Z)});
  };

  // A sample stores translation in XYZ and the angle around the up axis in W.
  auto RotError = [&](const Vector4A16 &rotation, float angle) {
    const float s = std::sin(angle * 0.5f);
    const Vector4A16 expected(up.X * s, up.Y * s, up.Z * s,
                              std::cos(angle * 0.5f));
    return std::max({std::abs(rotation.X - expected.X),
                     std::abs(rotation.Y - expected.Y),
                     std::abs(rotation.Z - expected.Z),
                     std::abs(rotation.W - expected.W)});
  };

  for (size_t f = 0; f < numFrames; f++) {
    const Vector4A16 sample = defan->GetRefFrame(f);
    uni::RTSValue value;
    defan->GetValue(value, static_cast<float>(f) * sampleStep);

    const float posError = PosError(value.translation, sample);
    TEST_LT(posError, tolerance);
    const float rotError = RotError(value.rotation, sample.W);
    TEST_LT(rotError, tolerance);

    // Halfway between two samples, translation is their average.
    if (f + 1 < numFrames) {
      const Vector4A16 next = defan->GetRefFrame(f + 1);
      defan->GetValue(value, (static_cast<float>(f) + 0.5f) * sampleStep);
      const float midError =
          PosError(value.translation, (sample + next) * 0.5f);
      TEST_LT(midError, tolerance);
    }
  }

  // The last sample is reached exactly at the end of the clip, and sampling
  // past the end stays on it.
  const Vector4A16 lastSample = defan->GetRefFrame(numFrames - 1);

  for (float time : {duration, duration * 1.5f}) {
    uni::RTSValue value;
    defan->GetValue(value, time);
    const float endError = PosError(value.translation, lastSample);
    TEST_LT(endError, tolerance);
  }

  return 0;
}

int test_defaultmotion() {
  pugi::xml_document doc;
  doc.load_file("animref.xml");

  int overallResult = 0;

  for (auto &v : versions) {
    for (auto &p : compiledFlags) {
      std::string curFile(v);
      curFile.append("animref");
      curFile.append(p);
      printline("Testing file: " << curFile);

      std::unique_ptr<IhkPackFile> curHk(IhkPackFile::Create(curFile));

      TEST_CHECK(curHk);

      auto rootNode = doc.first_child().first_child();

      for (auto &c : rootNode) {
        std::string_view childName = c.attribute("class").as_string();

        if (childName == "hkRootLevelContainer") {
          auto allClasses = curHk->GetClasses(childName);
          TEST_NOT_CHECK(allClasses.empty());
          overallResult |= test_rootcontainer(c, *allClasses.begin());
        } else if (childName == "hkaDefaultAnimatedReferenceFrame") {
          auto allClasses = curHk->GetClasses(childName);
          TEST_NOT_CHECK(allClasses.empty());
          overallResult |= test_defaultmotion(c, *allClasses.begin());
          overallResult |= test_defaultmotion_timing(*allClasses.begin());
        } else if (childName == "hkaAnimationContainer") {
          auto allClasses = curHk->GetClasses(childName);
          TEST_NOT_CHECK(allClasses.empty());
          overallResult |= test_animationcontainer(c, *allClasses.begin());
        } else if (childName == "hkaAnimationBinding") {
          auto allClasses = curHk->GetClasses(childName);
          TEST_NOT_CHECK(allClasses.empty());
          overallResult |= test_animationbinding(c, *allClasses.begin());
        }
      }

      // 21 samples over 0.666667 s is 30 fps; N / duration reported 31.
      auto anims = curHk->GetClasses(hkaAnimation::GetHash());
      TEST_NOT_CHECK(anims.empty());
      const uint32 frameRate =
          checked_deref_cast<const hkaAnimation>(anims.front())->FrameRate();
      TEST_EQUAL(frameRate, 30u);
    }
  }

  return overallResult;
}
