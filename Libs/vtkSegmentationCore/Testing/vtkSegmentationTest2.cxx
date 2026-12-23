/*==============================================================================

  Copyright (c) Laboratory for Percutaneous Surgery (PerkLab)
  Queen's University, Kingston, ON, Canada. All Rights Reserved.

  See COPYRIGHT.txt
  or http://www.slicer.org/copyright/copyright.txt for details.

  Unless required by applicable law or agreed to in writing, software
  distributed under the License is distributed on an "AS IS" BASIS,
  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
  See the License for the specific language governing permissions and
  limitations under the License.

  This file was originally developed by Kyle Sunderland, PerkLab, Queen's University
  and was supported through CANARIE's Research Software Program, and Cancer
  Care Ontario.

==============================================================================*/

// VTK includes
#include <vtkCallbackCommand.h>
#include <vtkDataArray.h>
#include <vtkNew.h>
#include <vtkVersion.h>
#include <vtkPointData.h>
#include <vtkPolyData.h>
#include <vtkSphereSource.h>
#include <vtkMatrix4x4.h>
#include <vtkImageAccumulate.h>

// STD includes
#include <iostream>
#include <limits>

// SegmentationCore includes
#include "vtkSegmentation.h"
#include "vtkSegment.h"
#include "vtkSegmentationConversionPath.h"
#include "vtkSegmentationConverter.h"
#include "vtkSegmentationConverterRule.h"
#include "vtkOrientedImageData.h"
#include "vtkOrientedImageDataResample.h"
#include "vtkSegmentationConverterFactory.h"
#include "vtkBinaryLabelmapToClosedSurfaceConversionRule.h"
#include "vtkClosedSurfaceToBinaryLabelmapConversionRule.h"

void CreateSpherePolyData(vtkPolyData* polyData, double center[3], double radius);
int CreateCubeLabelmap(vtkOrientedImageData* imageData, int extent[6]);

void SetReferenceGeometry(vtkSegmentation*);

//----------------------------------------------------------------------------
bool TestEffectiveExtent()
{
  vtkNew<vtkOrientedImageData> image;
  image->SetExtent(-65, 65, -5, 5, 10, 18);
  image->AllocateScalars(VTK_FLOAT, 1);
  constexpr float threshold = 0.5f;
  auto checkExtent = [&](const int expected[6])
  {
    int actual[6];
    const bool valid = vtkOrientedImageDataResample::CalculateEffectiveExtent(image, actual, threshold);
    if (valid != (expected[0] <= expected[1]))
    {
      std::cerr << "Unexpected effective extent validity" << std::endl;
      return false;
    }
    for (int i = 0; i < 6; ++i)
    {
      if (actual[i] != expected[i])
      {
        std::cerr << "Effective extent mismatch at index " << i << ": expected " << expected[i] << ", got " << actual[i] << std::endl;
        return false;
      }
    }
    return true;
  };

  // Neither equality nor NaN counts as foreground.
  vtkOrientedImageDataResample::FillImage(image, threshold);
  image->SetScalarComponentFromFloat(0, 0, 14, 0, std::numeric_limits<float>::quiet_NaN());
  const int empty[6] = { 0, -1, 0, -1, 0, -1 };
  if (!checkExtent(empty))
  {
    return false;
  }

  // Put each extreme on a different voxel and leave the central slice empty.
  image->SetScalarComponentFromFloat(0, 0, 10, 0, 1);
  image->SetScalarComponentFromFloat(0, 0, 18, 0, 1);
  image->SetScalarComponentFromFloat(0, -5, 12, 0, 1);
  image->SetScalarComponentFromFloat(0, 5, 16, 0, 1);
  image->SetScalarComponentFromFloat(-65, 1, 13, 0, 1);
  image->SetScalarComponentFromFloat(65, -1, 15, 0, 1);
  if (!checkExtent(image->GetExtent()))
  {
    return false;
  }

  // Erasing a face must shrink the box, even if a distant voxel survives.
  image->SetScalarComponentFromFloat(-65, 1, 13, 0, 0);
  image->SetScalarComponentFromFloat(-17, 2, 15, 0, 1);
  const int cropped[6] = { -17, 65, -5, 5, 10, 18 };
  return checkExtent(cropped);
}

//----------------------------------------------------------------------------
bool TestEffectiveExtentMultiComponent()
{
  // A voxel is in the effective extent if any of its components is above the threshold
  vtkNew<vtkOrientedImageData> image;
  image->SetExtent(-3, 96, 2, 8, -4, 1);
  image->AllocateScalars(VTK_SHORT, 3);
  image->GetPointData()->GetScalars()->Fill(0);
  int actual[6] = { 0 };
  if (vtkOrientedImageDataResample::CalculateEffectiveExtent(image, actual))
  {
    std::cerr << "Effective extent of an empty multi-component image is expected to be invalid" << std::endl;
    return false;
  }
  image->SetScalarComponentFromDouble(5, 3, -2, 2, 1);
  image->SetScalarComponentFromDouble(90, 7, 0, 0, 1);
  image->SetScalarComponentFromDouble(40, 4, -1, 1, 1);
  const int expected[6] = { 5, 90, 3, 7, -2, 0 };
  if (!vtkOrientedImageDataResample::CalculateEffectiveExtent(image, actual))
  {
    std::cerr << "Failed to compute effective extent of a multi-component image" << std::endl;
    return false;
  }
  for (int i = 0; i < 6; ++i)
  {
    if (actual[i] != expected[i])
    {
      std::cerr << "Multi-component effective extent mismatch at index " << i << ": expected " << expected[i] << ", got " << actual[i] << std::endl;
      return false;
    }
  }
  return true;
}

//----------------------------------------------------------------------------
bool TestSharedLabelmapConversion()
{
  // Generate sphere models
  vtkNew<vtkPolyData> spherePolyData1;
  double sphereCenter1[3] = { 0, 0, 0 };
  double sphereRadius1 = 1;
  CreateSpherePolyData(spherePolyData1.GetPointer(), sphereCenter1, sphereRadius1);

  vtkNew<vtkPolyData> spherePolyData2;
  double sphereCenter2[3] = { -1, -1, -1 };
  double sphereRadius2 = 2;
  CreateSpherePolyData(spherePolyData2.GetPointer(), sphereCenter2, sphereRadius2);

  vtkNew<vtkPolyData> spherePolyData3;
  double sphereCenter3[3] = { 5, 5, 5 };
  double sphereRadius3 = 2;
  CreateSpherePolyData(spherePolyData3.GetPointer(), sphereCenter3, sphereRadius3);

  // Create segments
  vtkNew<vtkSegment> sphereSegment1;
  sphereSegment1->SetName("sphere1");
  sphereSegment1->AddRepresentation(vtkSegmentationConverter::GetSegmentationClosedSurfaceRepresentationName(), spherePolyData1.GetPointer());

  vtkNew<vtkSegment> sphereSegment2;
  sphereSegment2->SetName("sphere2");
  sphereSegment2->AddRepresentation(vtkSegmentationConverter::GetSegmentationClosedSurfaceRepresentationName(), spherePolyData2.GetPointer());

  vtkNew<vtkSegment> sphereSegment3;
  sphereSegment3->SetName("sphere3");
  sphereSegment3->AddRepresentation(vtkSegmentationConverter::GetSegmentationClosedSurfaceRepresentationName(), spherePolyData3.GetPointer());

  vtkNew<vtkSegmentation> segmentation;
  segmentation->SetSourceRepresentationName(vtkSegmentationConverter::GetClosedSurfaceRepresentationName());
  segmentation->AddSegment(sphereSegment1);
  segmentation->AddSegment(sphereSegment2);
  segmentation->AddSegment(sphereSegment3);
  SetReferenceGeometry(segmentation);

  int numClosedSurfaceLayers = segmentation->GetNumberOfLayers(vtkSegmentationConverter::GetClosedSurfaceRepresentationName());
  if (numClosedSurfaceLayers != 3)
  {
    std::cerr << __LINE__ << ": Invalid number of closed surface layers " << numClosedSurfaceLayers << " should be 3" << std::endl;
    return false;
  }

  segmentation->CreateRepresentation(vtkSegmentationConverter::GetBinaryLabelmapRepresentationName());

  int numBinaryLabelmapLayers = segmentation->GetNumberOfLayers(vtkSegmentationConverter::GetBinaryLabelmapRepresentationName());
  if (numBinaryLabelmapLayers != 2)
  {
    std::cerr << __LINE__ << ": Invalid number of binary labelmap layers " << numBinaryLabelmapLayers << " should be 2" << std::endl;
    return false;
  }

  std::vector<std::string> sharedSegmentIDs;
  segmentation->GetSegmentIDsSharingBinaryLabelmapRepresentation(segmentation->GetSegmentIdBySegment(sphereSegment1), sharedSegmentIDs, true);
  if (sharedSegmentIDs.size() != 2)
  {
    std::cerr << __LINE__ << ": Invalid number of shared labelmaps for segment " << sphereSegment1->GetName() << ": " << sharedSegmentIDs.size() << " should be 2" << std::endl;
    return false;
  }

  segmentation->GetSegmentIDsSharingBinaryLabelmapRepresentation(segmentation->GetSegmentIdBySegment(sphereSegment2), sharedSegmentIDs, true);
  if (sharedSegmentIDs.size() != 1)
  {
    std::cerr << __LINE__ << ": Invalid number of shared labelmaps for segment " << sphereSegment2->GetName() << ": " << sharedSegmentIDs.size() << " should be 1" << std::endl;
    return false;
  }

  return true;
}

bool TestSharedLabelmapCollapse()
{
  vtkNew<vtkOrientedImageData> cubeImage1;
  int extent1[6] = { 0, 2, 0, 2, 0, 2 };
  int imageCount1 = CreateCubeLabelmap(cubeImage1, extent1);

  vtkNew<vtkOrientedImageData> cubeImage2;
  int extent2[6] = { -2, 2, -2, 2, -2, 2 };
  int imageCount2 = CreateCubeLabelmap(cubeImage2, extent2);

  vtkNew<vtkOrientedImageData> cubeImage3;
  int extent3[6] = { 0, 2, 0, 2, 0, 2 };
  int imageCount3 = CreateCubeLabelmap(cubeImage3, extent3);

  vtkNew<vtkOrientedImageData> cubeImage4;
  int extent4[6] = { 3, 5, 3, 5, 3, 5 };
  int imageCount4 = CreateCubeLabelmap(cubeImage4, extent4);

  vtkNew<vtkOrientedImageData> emptyImage1; // 1 pixel, empty label
  int emptyExtent1[6] = { 0, 0, 0, 0, 0, 0 };
  emptyImage1->SetExtent(emptyExtent1);
  emptyImage1->AllocateScalars(VTK_CHAR, 1);
  emptyImage1->GetPointData()->GetScalars()->Fill(0.0);

  vtkNew<vtkOrientedImageData> emptyImage2; // 0 pixels
  int emptyExtent2[6] = { 0, -1, 0, -1, 0, -1 };
  emptyImage2->SetExtent(emptyExtent2);
  emptyImage2->AllocateScalars(VTK_CHAR, 1);

  vtkNew<vtkSegment> segment1;
  segment1->SetName("cube1");
  segment1->AddRepresentation(vtkSegmentationConverter::GetBinaryLabelmapRepresentationName(), cubeImage1);

  vtkNew<vtkSegment> segment2;
  segment2->SetName("cube2");
  segment2->AddRepresentation(vtkSegmentationConverter::GetBinaryLabelmapRepresentationName(), cubeImage2);

  vtkNew<vtkSegment> segment3;
  segment3->SetName("cube3");
  segment3->AddRepresentation(vtkSegmentationConverter::GetBinaryLabelmapRepresentationName(), cubeImage3);

  vtkNew<vtkSegment> segment4;
  segment4->SetName("cube4");
  segment4->AddRepresentation(vtkSegmentationConverter::GetBinaryLabelmapRepresentationName(), cubeImage4);

  vtkNew<vtkSegment> segment5;
  segment5->SetName("empty1");
  segment5->AddRepresentation(vtkSegmentationConverter::GetBinaryLabelmapRepresentationName(), emptyImage1);

  vtkNew<vtkSegment> segment6;
  segment6->SetName("empty2");
  segment6->AddRepresentation(vtkSegmentationConverter::GetBinaryLabelmapRepresentationName(), emptyImage2);

  std::vector<std::pair<vtkSegment*, int>> segments = {
    { segment1, imageCount1 }, { segment2, imageCount2 }, { segment5, 0 }, { segment3, imageCount3 }, { segment4, imageCount4 }, { segment6, 0 },
  };

  vtkNew<vtkSegmentation> segmentation;
  segmentation->SetSourceRepresentationName(vtkSegmentationConverter::GetBinaryLabelmapRepresentationName());
  for (auto segment : segments)
  {
    segmentation->AddSegment(segment.first);
  }

  {
    int expectedNumberOfLayers = segments.size();
    int numberOfLayers = 0;
    numberOfLayers = segmentation->GetNumberOfLayers();
    if (numberOfLayers != expectedNumberOfLayers)
    {
      std::cerr << "Invalid number of layers " << numberOfLayers << " should be " << expectedNumberOfLayers << std::endl;
      return false;
    }
  }

  /////////////////////////////////////
  segmentation->CollapseBinaryLabelmaps(false); // Merge to multiple layers

  {
    int expectedNumberOfLayers = 3;
    int numberOfLayers = segmentation->GetNumberOfLayers();
    if (numberOfLayers != expectedNumberOfLayers)
    {
      std::cerr << "Safe merge failed: Invalid number of layers " << numberOfLayers << " should be " << expectedNumberOfLayers << std::endl;
      return false;
    }
  }

  vtkNew<vtkImageAccumulate> imageAccumulate;
  double frequency = 0.0;

  for (size_t i = 0; i < segments.size(); ++i)
  {
    vtkSegment* segment = segments[i].first;
    int expectedFrequency = segments[i].second;

    vtkOrientedImageData* segmentLabelmap = vtkOrientedImageData::SafeDownCast(segment->GetRepresentation(vtkSegmentationConverter::GetBinaryLabelmapRepresentationName()));
    double labelValue = segment->GetLabelValue();
    imageAccumulate->SetInputData(segmentLabelmap);
    imageAccumulate->Update();
    frequency = imageAccumulate->GetOutput()->GetPointData()->GetScalars()->GetTuple1((vtkIdType)labelValue);
    if (frequency != expectedFrequency)
    {
      std::cerr << "Invalid number of voxels in " << segment->GetName() << " " << frequency << " should be " << expectedFrequency << std::endl;
      return false;
    }
  }

  /////////////////////////////////////
  segmentation->CollapseBinaryLabelmaps(true); // Overwrite merge

  {
    int expectedNumberOfLayers = 1;
    int numberOfLayers = segmentation->GetNumberOfLayers();
    if (numberOfLayers != expectedNumberOfLayers)
    {
      std::cerr << "Overwrite merge failed: Invalid number of layers " << numberOfLayers << " should be " << expectedNumberOfLayers << std::endl;
      return false;
    }
  }

  segments[0] = { segment1, 0 };                         // overlapping segment overwrites full segment
  segments[1] = { segment2, imageCount2 - imageCount3 }; // overlapping segment removes some voxels
  for (size_t i = 0; i < segments.size(); ++i)
  {
    vtkSegment* segment = segments[i].first;
    int expectedFrequency = segments[i].second;

    vtkOrientedImageData* segmentLabelmap = vtkOrientedImageData::SafeDownCast(segment->GetRepresentation(vtkSegmentationConverter::GetBinaryLabelmapRepresentationName()));
    double labelValue = segment->GetLabelValue();
    imageAccumulate->SetInputData(segmentLabelmap);
    imageAccumulate->Update();
    frequency = imageAccumulate->GetOutput()->GetPointData()->GetScalars()->GetTuple1((vtkIdType)labelValue);
    if (frequency != expectedFrequency)
    {
      std::cerr << "Invalid number of voxels in " << segment->GetName() << " " << frequency << " should be " << expectedFrequency << std::endl;
      return false;
    }
  }

  /////////////////////////////////////
  segmentation->SeparateSegmentLabelmap(segmentation->GetSegmentIdBySegment(segment1));

  {
    int expectedNumberOfLayers = 2;
    int numberOfLayers = segmentation->GetNumberOfLayers();
    if (numberOfLayers != expectedNumberOfLayers)
    {
      std::cerr << "Separate segment labelmap failed: Invalid number of layers " << numberOfLayers << " should be " << expectedNumberOfLayers << std::endl;
      return false;
    }
  }

  return true;
}

//----------------------------------------------------------------------------
bool TestSharedLabelmapCasting()
{
  vtkNew<vtkOrientedImageData> labelmap;
  labelmap->SetDimensions(1, 1, 1);
  labelmap->AllocateScalars(VTK_UNSIGNED_CHAR, 1);

  vtkNew<vtkSegment> segment;
  segment->SetName("Segment");
  segment->AddRepresentation(vtkSegmentationConverter::GetSegmentationBinaryLabelmapRepresentationName(), labelmap);

  vtkNew<vtkSegmentation> segmentation;
  segmentation->AddSegment(segment);

  if (labelmap->GetScalarType() != VTK_UNSIGNED_CHAR)
  {
    std::cerr << "Invalid scalar type " << labelmap->GetScalarType() << " should be " << VTK_UNSIGNED_CHAR << std::endl;
    return false;
  }

  for (int i = 0; i < 254; ++i)
  {
    segmentation->AddEmptySegment();
  }

  if (labelmap->GetScalarType() != VTK_UNSIGNED_CHAR)
  {
    std::cerr << "Invalid scalar type " << labelmap->GetScalarType() << " should be " << VTK_UNSIGNED_CHAR << std::endl;
    return false;
  }

  segmentation->AddEmptySegment();
  if (labelmap->GetScalarType() != VTK_UNSIGNED_SHORT)
  {
    std::cerr << "Invalid scalar type " << labelmap->GetScalarType() << " should be " << VTK_UNSIGNED_SHORT << std::endl;
    return false;
  }

  vtkOrientedImageDataResample::CastImageForValue(labelmap, VTK_UNSIGNED_SHORT_MAX + 1);
  if (labelmap->GetScalarType() != VTK_UNSIGNED_INT)
  {
    std::cerr << "Invalid scalar type " << labelmap->GetScalarType() << " should be " << VTK_UNSIGNED_INT << std::endl;
    return false;
  }

  return true;
}

//----------------------------------------------------------------------------
bool TestLabelmapFloatToIntegerConversion(int scalarType)
{

  int numberOfValues = 5;
  double values[5] = { -2.0, -1.0, 0.0, 1.0, 2.0 };
  int numberOfOffsets = 7;
  double offsets[7] = { -0.3, -0.1, -0.01, 0.0, 0.01, 0.1, 0.3 };

  vtkNew<vtkOrientedImageData> labelmap;
  labelmap->SetDimensions(numberOfValues, numberOfOffsets, 1);
  labelmap->AllocateScalars(scalarType, 1);
  for (int i = 0; i < numberOfValues; ++i)
  {
    for (int j = 0; j < numberOfOffsets; ++j)
    {
      labelmap->SetScalarComponentFromDouble(i, j, 0, 0, values[i] + offsets[j]);
    }
  }

  if (!vtkOrientedImageDataResample::CastSegmentationToSmallestIntegerType(labelmap))
  {
    std::cerr << "Unable to convert labelmap of type: " << vtkImageScalarTypeNameMacro(labelmap->GetScalarType()) << " to integer type" << std::endl;
    return false;
  }

  for (int i = 0; i < numberOfValues; ++i)
  {
    for (int j = 0; j < numberOfOffsets; ++j)
    {
      double value = labelmap->GetScalarComponentAsDouble(i, j, 0, 0);
      double expectedValue = std::trunc(values[i] + offsets[j]); // Casting from float to integer we expect truncation
      if (value != expectedValue)
      {
        std::cerr << "Invalid value at index " << i << ", " << j << std::endl;
        std::cerr << "\tOriginal value:" << values[i] << std::endl;
        std::cerr << "\tOffset:" << offsets[j] << std::endl;
        std::cerr << "\tScalar value: " << value << std::endl;
        std::cerr << "\tExpected value: " << expectedValue << std::endl;
        std::cerr << "\tOriginal type: " << vtkImageScalarTypeNameMacro(scalarType) << std::endl;
        std::cerr << "\tInteger type: " << vtkImageScalarTypeNameMacro(labelmap->GetScalarType()) << std::endl;
        return false;
      }
    }
  }

  return true;
}

//----------------------------------------------------------------------------
bool TestLabelmapValidation()
{
  vtkNew<vtkOrientedImageData> labelmap;
  labelmap->SetDimensions(1, 1, 1);

  int ret = vtkOrientedImageDataResample::TYPE_ERROR;

  labelmap->AllocateScalars(VTK_UNSIGNED_CHAR, 1);
  labelmap->SetScalarComponentFromDouble(0, 0, 0, 0, 0.0);
  ret = vtkOrientedImageDataResample::IsImageScalarTypeValid(labelmap);
  if (ret != vtkOrientedImageDataResample::TYPE_OK)
  {
    std::cerr << "Invalid return value " << ret << " should be " << vtkOrientedImageDataResample::TYPE_OK << std::endl;
    return false;
  }

  labelmap->AllocateScalars(VTK_LONG, 1);
  labelmap->SetScalarComponentFromDouble(0, 0, 0, 0, 0.0);
  ret = vtkOrientedImageDataResample::IsImageScalarTypeValid(labelmap);
  if (ret != vtkOrientedImageDataResample::TYPE_CONVERSION_NEEDED)
  {
    std::cerr << "Invalid return value " << ret << " should be " << vtkOrientedImageDataResample::TYPE_CONVERSION_NEEDED << std::endl;
    return false;
  }

  labelmap->AllocateScalars(VTK_DOUBLE, 1);
  labelmap->SetScalarComponentFromDouble(0, 0, 0, 0, VTK_DOUBLE_MAX);
  ret = vtkOrientedImageDataResample::IsImageScalarTypeValid(labelmap);
  if (ret != vtkOrientedImageDataResample::TYPE_CONVERSION_CLAMPING_NEEDED)
  {
    std::cerr << "Invalid return value " << ret << " should be " << vtkOrientedImageDataResample::TYPE_CONVERSION_CLAMPING_NEEDED << std::endl;
    return false;
  }

  labelmap->AllocateScalars(VTK_FLOAT, 1);
  labelmap->SetScalarComponentFromDouble(0, 0, 0, 0, 0.0);
  ret = vtkOrientedImageDataResample::IsImageScalarTypeValid(labelmap);
  if (ret != vtkOrientedImageDataResample::TYPE_CONVERSION_TRUNCATION_NEEDED)
  {
    std::cerr << "Invalid return value " << ret << " should be " << vtkOrientedImageDataResample::TYPE_CONVERSION_TRUNCATION_NEEDED << std::endl;
    return false;
  }

  return true;
}

//----------------------------------------------------------------------------
void IncrementErrorCounter(vtkObject* vtkNotUsed(caller), unsigned long vtkNotUsed(eventId), void* clientData, void* vtkNotUsed(callData))
{
  int* numberOfErrors = static_cast<int*>(clientData);
  ++(*numberOfErrors);
}

//----------------------------------------------------------------------------
bool TestEmptyLabelmapToClosedSurfaceConversion()
{
  // Closed surface of a segment must become empty when the segment is cleared
  // (the labelmap of a cleared segment has no voxels and therefore no scalar type).

  vtkNew<vtkOrientedImageData> labelmap;
  int extent[6] = { 0, 9, 0, 9, 0, 9 };
  CreateCubeLabelmap(labelmap, extent);

  vtkNew<vtkSegment> segment;
  segment->SetName("Segment");
  segment->AddRepresentation(vtkSegmentationConverter::GetSegmentationBinaryLabelmapRepresentationName(), labelmap);

  vtkNew<vtkSegmentation> segmentation;
  segmentation->SetSourceRepresentationName(vtkSegmentationConverter::GetSegmentationBinaryLabelmapRepresentationName());
  segmentation->AddSegment(segment);
  std::string segmentId = segmentation->GetSegmentIdBySegment(segment);

  if (!segmentation->CreateRepresentation(vtkSegmentationConverter::GetSegmentationClosedSurfaceRepresentationName()))
  {
    std::cerr << __LINE__ << ": Failed to create closed surface representation" << std::endl;
    return false;
  }
  vtkPolyData* closedSurface = vtkPolyData::SafeDownCast(segment->GetRepresentation(vtkSegmentationConverter::GetSegmentationClosedSurfaceRepresentationName()));
  if (!closedSurface || closedSurface->GetNumberOfPoints() == 0)
  {
    std::cerr << __LINE__ << ": Closed surface of a non-empty segment is empty" << std::endl;
    return false;
  }

  // Count the errors that the conversion rules of the segmentation log
  vtkNew<vtkSegmentationConversionPaths> paths;
  segmentation->GetPossibleConversions(vtkSegmentationConverter::GetSegmentationClosedSurfaceRepresentationName(), paths);
  vtkSegmentationConversionPath* cheapestPath = vtkSegmentationConverter::GetCheapestPath(paths);
  if (!cheapestPath)
  {
    std::cerr << __LINE__ << ": Failed to find conversion path to closed surface representation" << std::endl;
    return false;
  }
  int numberOfErrors = 0;
  vtkNew<vtkCallbackCommand> errorObserver;
  errorObserver->SetCallback(IncrementErrorCounter);
  errorObserver->SetClientData(&numberOfErrors);
  for (int ruleIndex = 0; ruleIndex < cheapestPath->GetNumberOfRules(); ++ruleIndex)
  {
    cheapestPath->GetRule(ruleIndex)->AddObserver(vtkCommand::ErrorEvent, errorObserver);
  }

  // Clear the segment and update the closed surface representation
  segmentation->ClearSegment(segmentId);
  bool converted = segmentation->CreateRepresentation(vtkSegmentationConverter::GetSegmentationClosedSurfaceRepresentationName(), true);

  for (int ruleIndex = 0; ruleIndex < cheapestPath->GetNumberOfRules(); ++ruleIndex)
  {
    cheapestPath->GetRule(ruleIndex)->RemoveObserver(errorObserver);
  }
  if (numberOfErrors != 0)
  {
    std::cerr << __LINE__ << ": " << numberOfErrors << " errors were logged during closed surface conversion of a cleared segment" << std::endl;
    return false;
  }
  if (!converted)
  {
    std::cerr << __LINE__ << ": Failed to update closed surface representation of a cleared segment" << std::endl;
    return false;
  }
  closedSurface = vtkPolyData::SafeDownCast(segment->GetRepresentation(vtkSegmentationConverter::GetSegmentationClosedSurfaceRepresentationName()));
  if (!closedSurface)
  {
    std::cerr << __LINE__ << ": Closed surface representation of a cleared segment is missing" << std::endl;
    return false;
  }
  if (closedSurface->GetNumberOfPoints() != 0)
  {
    std::cerr << __LINE__ << ": Closed surface of a cleared segment has " << closedSurface->GetNumberOfPoints() << " points, should be empty" << std::endl;
    return false;
  }

  return true;
}

//----------------------------------------------------------------------------
int vtkSegmentationTest2(int vtkNotUsed(argc), char* vtkNotUsed(argv)[])
{
  // Register converter rules
  vtkSegmentationConverterFactory::GetInstance()->RegisterConverterRule(vtkSmartPointer<vtkBinaryLabelmapToClosedSurfaceConversionRule>::New());
  vtkSegmentationConverterFactory::GetInstance()->RegisterConverterRule(vtkSmartPointer<vtkClosedSurfaceToBinaryLabelmapConversionRule>::New());

  if (!TestEffectiveExtent())
  {
    return EXIT_FAILURE;
  }

  if (!TestEffectiveExtentMultiComponent())
  {
    return EXIT_FAILURE;
  }

  if (!TestSharedLabelmapConversion())
  {
    return EXIT_FAILURE;
  }

  if (!TestSharedLabelmapCollapse())
  {
    return EXIT_FAILURE;
  }

  if (!TestSharedLabelmapCasting())
  {
    return EXIT_FAILURE;
  }

  if (!TestLabelmapFloatToIntegerConversion(VTK_FLOAT))
  {
    return EXIT_FAILURE;
  }

  if (!TestLabelmapFloatToIntegerConversion(VTK_DOUBLE))
  {
    return EXIT_FAILURE;
  }

  if (!TestLabelmapValidation())
  {
    return EXIT_FAILURE;
  }

  if (!TestEmptyLabelmapToClosedSurfaceConversion())
  {
    return EXIT_FAILURE;
  }

  return EXIT_SUCCESS;
}

//----------------------------------------------------------------------------
void SetReferenceGeometry(vtkSegmentation* segmentation)
{
  //// Create non-default reference geometry for conversion
  vtkNew<vtkMatrix4x4> referenceGeometryMatrix;
  referenceGeometryMatrix->Identity();
  referenceGeometryMatrix->SetElement(0, 0, 0.1);
  referenceGeometryMatrix->SetElement(1, 1, 0.1);
  referenceGeometryMatrix->SetElement(2, 2, 0.1);
  int referenceGeometryExtent[6] = { -50, 50, -50, 50, -50, 50 };
  std::string referenceGeometryString = vtkSegmentationConverter::SerializeImageGeometry(referenceGeometryMatrix.GetPointer(), referenceGeometryExtent);
  segmentation->SetConversionParameter(vtkSegmentationConverter::GetReferenceImageGeometryParameterName(), referenceGeometryString);
}

//----------------------------------------------------------------------------
void CreateSpherePolyData(vtkPolyData* polyData, double center[3], double radius)
{
  vtkNew<vtkSphereSource> sphere;
  sphere->SetCenter(center);
  sphere->SetRadius(radius);
  sphere->Update();
  polyData->ShallowCopy(sphere->GetOutput());
}

//----------------------------------------------------------------------------
int CreateCubeLabelmap(vtkOrientedImageData* imageData, int extent[6])
{
  // Create new one because by default the direction is identity, origin is zeros and spacing is ones
  vtkNew<vtkOrientedImageData> identityImageData;
  imageData->SetExtent(extent);
  imageData->AllocateScalars(VTK_UNSIGNED_CHAR, 1);
  imageData->GetPointData()->GetScalars()->Fill(0.0);

  unsigned char* imagePtr = (unsigned char*)imageData->GetScalarPointer();
  int size = (extent[1] - extent[0] + 1) * (extent[3] - extent[2] + 1) * (extent[5] - extent[4] + 1);
  memset(imagePtr, 1, (size * imageData->GetScalarSize() * imageData->GetNumberOfScalarComponents()));
  return size;
}
