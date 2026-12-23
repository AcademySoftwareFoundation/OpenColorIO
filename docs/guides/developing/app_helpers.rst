..
  SPDX-License-Identifier: CC-BY-4.0
  Copyright Contributors to the OpenColorIO Project.

.. _app_helpers:

Application Helpers
===================

OCIO v2 includes a collection of helper code intended to ease the development
of applications.  This is located in src/OpenColorIO/apphelpers.

There are helpers for tasks such as:

* Building application color space menus that are able to filter by category and 
  that are able to display hierarchical menus.

* Building a viewing pipeline for an application viewport with dynamic exposure
  adjustment.

* Writing a color picker that handles scene-linear color encodings well.

* Adding new color spaces or new views to a config file.

.. _app_helpers_colorspace_menu:

Building a color space menu
***************************

``ColorSpaceMenuHelper`` builds the list of color spaces an application shows in a
menu, already filtered by what the menu is for and ordered the way the config author
intended. It is configured with a ``ColorSpaceMenuParameters`` object:

* **App categories** (``setAppCategories``): a comma-separated list such as
  ``"file-io"`` or ``"working-space"``. Only color spaces with one of these
  categories are listed. Use the categories that describe the purpose of the menu.
* **Encodings** (``setEncodings``): restricts the menu to color spaces with one of
  these encodings, for example ``"scene-linear"`` for a working-space menu.
* **User categories** (``setUserCategories``): an extra filter chosen by the user.
  If the ``OCIO_USER_CATEGORIES`` environment variable is set, it replaces this value.
* **Role** (``setRole``): when set to a valid role, the menu contains only that role
  and the other parameters are ignored.
* ``setIncludeRoles``, ``setIncludeNamedTransforms`` and ``setIncludeColorSpaces``
  choose which kinds of items appear. By default only color spaces are listed.
* ``addColorSpace`` adds a specific item even if the filters would leave it out, for
  example the color space currently selected in the application.

Each menu item has a **name**, a **UI name**, a description and a family. The family
is split into **hierarchy levels** (using the config's family separator), which are
meant to become sub-menus. Show the UI name to the user, but save the name: the UI
name is not guaranteed to stay the same between releases, and currently the two only
differ for roles.

.. _app_helpers_colorspace_menu_cpp:

C++
+++

.. code-block:: cpp

   #include <OpenColorIO/OpenColorIO.h>
   namespace OCIO = OCIO_NAMESPACE;

   OCIO::ConstConfigRcPtr config = OCIO::GetCurrentConfig();

   // A menu for choosing the color space of an image being read or written.
   OCIO::ColorSpaceMenuParametersRcPtr params = OCIO::ColorSpaceMenuParameters::Create(config);
   params->setAppCategories("file-io");

   OCIO::ColorSpaceMenuHelperRcPtr menu = OCIO::ColorSpaceMenuHelper::Create(params);

   for (size_t i = 0; i < menu->getNumColorSpaces(); ++i)
   {
       // Sub-menu path, e.g. "Input" > "ARRI".
       std::string path;
       for (size_t level = 0; level < menu->getNumHierarchyLevels(i); ++level)
       {
           path += std::string(menu->getHierarchyLevel(i, level)) + " > ";
       }
       // Show the UI name; store menu->getName(i) when the user picks it.
       std::cout << path << menu->getUIName(i) << std::endl;
   }

   // Restoring a saved choice: find the menu item from the stored name.
   const size_t selected = menu->getIndexFromName("ACEScg");

.. _app_helpers_colorspace_menu_python:

Python
++++++

.. code-block:: py

   import PyOpenColorIO as OCIO

   config = OCIO.GetCurrentConfig()

   # A working-space menu: color spaces meant to be working spaces, in scene-linear.
   params = OCIO.ColorSpaceMenuParameters(config)
   params.setAppCategories("working-space")
   params.setEncodings("scene-linear")

   menu = OCIO.ColorSpaceMenuHelper(params)

   for i in range(menu.getNumColorSpaces()):
       levels = list(menu.getHierarchyLevels(i))   # sub-menus, e.g. ["Input", "ARRI"]
       print(" > ".join(levels + [menu.getUIName(i)]))

   # A menu with a single entry for a role. The UI name includes the color space
   # the role points to, e.g. "scene_linear (ACEScg)".
   params = OCIO.ColorSpaceMenuParameters(config)
   params.setRole(OCIO.ROLE_SCENE_LINEAR)
   menu = OCIO.ColorSpaceMenuHelper(params)
   print(menu.getName(0), "->", menu.getUIName(0))


