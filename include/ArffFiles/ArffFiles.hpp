#ifndef ARFFFILES_HPP
#define ARFFFILES_HPP

// Umbrella header for the ArffFiles v2 modular library.
//
// Public entry points (all in namespace ArffFiles):
//   - ArffFiles::ArffFiles  - the ARFF reader
//   - ArffFiles::ArffData / ArffFiles::DataLayout - feature-matrix storage
//   - ArffFiles::ArffEncoder - categorical label encoder
//   - ArffFiles::ArffSummary - lightweight file summary
//
// Usage:
//   #include "ArffFiles/ArffFiles.hpp"
//   ArffFiles::ArffFiles arff;
//   arff.load("iris.arff");

#include "ArffFiles/ArffEncoder.hpp"
#include "ArffFiles/ArffData.hpp"
#include "ArffFiles/ArffFilesImpl.hpp"

#endif // ARFFFILES_HPP
