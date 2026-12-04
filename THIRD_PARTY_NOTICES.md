# Third-party notices

The lesson packages (`.eap`) contain code from this repository and, in lesson 4, a pre-trained model with its labels file. They link at run time against libraries that are part of AXIS OS (GLib, Cairo, Axoverlay 2, the legacy axoverlay, bbox, VDO, larod, axparameter), which are not distributed here.

## Model and labels in lesson 4's package

Downloaded by the lesson's `Dockerfile` (and the legacy version's) from a pinned commit of [google-coral/test_data](https://github.com/google-coral/test_data) and checked with SHA-256, with that repository's Apache-2.0 license. Where they come from and the license text are added to the package's `LICENSE`, which the camera shows.

| Component | License |
| --- | --- |
| SSD MobileNet v2 (`ssd_mobilenet_v2_coco_quant_postprocess.tflite`, COCO) and `coco_labels.txt` | Apache-2.0 |

## Used to build the lessons

| Component | License | Use |
| --- | --- | --- |
| [AXIS ACAP Native SDK](https://github.com/AxisCommunications/acap-native-sdk) container image | Axis license terms | Compiler, libraries and `acap-build`, downloaded at build time |

## Used to build the website (development only, not distributed)

| Component | License |
| --- | --- |
| [marked](https://github.com/markedjs/marked) | MIT |
| [Playwright](https://github.com/microsoft/playwright) | Apache-2.0 |
| [sharp](https://github.com/lovell/sharp) | Apache-2.0 |

## References

The lesson code was written for this tutorial. The Axoverlay 2, axoverlay and Bounding Box patterns follow the [ACAP Native SDK examples](https://github.com/AxisCommunications/acap-native-sdk-examples) (Apache-2.0), which are recommended further reading.
