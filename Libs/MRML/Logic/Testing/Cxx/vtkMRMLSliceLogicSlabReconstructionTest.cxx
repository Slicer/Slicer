
#include <vtkMRMLScene.h>
#include <vtkMRMLSliceNode.h>
#include <vtkMRMLSliceLogic.h>
#include <vtkMRMLSliceLayerLogic.h>
#include <vtkMRMLSliceCompositeNode.h>
#include <vtkMRMLScalarVolumeNode.h>
#include <vtkMRMLScalarVolumeDisplayNode.h>

#include <vtkImageData.h>
#include <vtkImageReslice.h>
#include <vtkNew.h>

#include <cmath>
#include <cstdlib>
#include <iostream>

namespace
{

bool CheckSlabIntensity(vtkMRMLSliceNode* sliceNode, vtkImageReslice* reslice, int mode, double expected)
{
  sliceNode->SetSlabReconstructionType(mode);
  reslice->Update();

  vtkImageData* output = reslice->GetOutput();

  if (!output || output->GetNumberOfPoints() == 0)
  {
    std::cerr << "Invalid reslice output" << std::endl;
    return false;
  }

  int* extent = output->GetExtent();

  const double actual = output->GetScalarComponentAsDouble((extent[0] + extent[1] + 1) / 2, (extent[2] + extent[3] + 1) / 2, (extent[4] + extent[5] + 1) / 2, 0);

  constexpr double tolerance = 0.01;

  if (!std::isfinite(actual) || std::abs(actual - expected) > tolerance)
  {
    std::cerr << "Slab mode: " << mode << ", expected: " << expected << ", actual: " << actual << std::endl;
    return false;
  }

  return true;
}

} // namespace

int vtkMRMLSliceLogicSlabReconstructionTest(int, char*[])
{
  vtkNew<vtkMRMLScene> scene;
  vtkMRMLSliceNode::AddDefaultSliceOrientationPresets(scene.GetPointer());

  vtkNew<vtkMRMLSliceLogic> sliceLogic;
  sliceLogic->SetMRMLScene(scene.GetPointer());
  sliceLogic->AddSliceNode("Red");
  sliceLogic->ResizeSliceNode(64, 64);

  vtkMRMLSliceNode* sliceNode = sliceLogic->GetSliceNode();
  sliceNode->SetOrientationToAxial();
  sliceNode->SetSliceResolutionMode(vtkMRMLSliceNode::SliceResolutionMatch2DView);

  vtkNew<vtkMRMLSliceLayerLogic> sliceLayerLogic;
  sliceLogic->SetBackgroundLayer(sliceLayerLogic.GetPointer());

  vtkNew<vtkImageData> image;
  image->SetDimensions(64, 64, 101);
  image->AllocateScalars(VTK_FLOAT, 1);

  for (int z = 0; z < 101; ++z)
  {
    for (int y = 0; y < 64; ++y)
    {
      for (int x = 0; x < 64; ++x)
      {
        image->SetScalarComponentFromDouble(x, y, z, 0, z * 2.0);
      }
    }
  }

  vtkNew<vtkMRMLScalarVolumeNode> volume;
  scene->AddNode(volume.GetPointer());

  volume->SetAndObserveImageData(image.GetPointer());
  volume->SetSpacing(1.0, 1.0, 2.0);
  volume->SetOrigin(-32.0, -32.0, -100.0);
  volume->CreateDefaultDisplayNodes();

  sliceLogic->GetSliceCompositeNode()->SetBackgroundVolumeID(volume->GetID());

  sliceLogic->SetSliceOffset(0.0);

  vtkImageReslice* reslice = sliceLogic->GetBackgroundLayer()->GetReslice();

  if (!reslice)
  {
    std::cerr << "Missing reslice filter" << std::endl;
    return EXIT_FAILURE;
  }

  sliceNode->SetSlabReconstructionEnabled(true);

  const double thicknesses[] = { 0.5, 1.0, 2.0, 5.5, 10.0, 20.0 };
  const double oversamplingFactors[] = { 1.0, 2.0, 3.0 };

  for (double thickness : thicknesses)
  {
    sliceNode->SetSlabReconstructionThickness(thickness);

    for (double factor : oversamplingFactors)
    {
      sliceNode->SetSlabReconstructionOversamplingFactor(factor);

      std::cout << "Thickness: " << thickness << ", oversampling: " << factor << std::endl;

      if (!CheckSlabIntensity(sliceNode, reslice, VTK_IMAGE_SLAB_MIN, 100.0 - thickness / 2.0)
          || !CheckSlabIntensity(sliceNode, reslice, VTK_IMAGE_SLAB_MAX, 100.0 + thickness / 2.0) || !CheckSlabIntensity(sliceNode, reslice, VTK_IMAGE_SLAB_MEAN, 100.0))
      {
        return EXIT_FAILURE;
      }
    }
  }

  sliceNode->SetSlabReconstructionEnabled(false);

  if (!CheckSlabIntensity(sliceNode, reslice, VTK_IMAGE_SLAB_MIN, 100.0) || !CheckSlabIntensity(sliceNode, reslice, VTK_IMAGE_SLAB_MAX, 100.0)
      || !CheckSlabIntensity(sliceNode, reslice, VTK_IMAGE_SLAB_MEAN, 100.0))
  {
    return EXIT_FAILURE;
  }

  if (reslice->GetSlabNumberOfSlices() != 1 || reslice->GetSlabSliceSpacingFraction() != 1.0)
  {
    std::cerr << "Disabled slab did not restore single-slice sampling" << std::endl;
    return EXIT_FAILURE;
  }

  return EXIT_SUCCESS;
}
