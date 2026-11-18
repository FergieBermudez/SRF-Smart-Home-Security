// =====================================================================
//  cam_secrets_example.h - TEMPLATE, safe to upload to GitHub
//  Copy this file to  cam_secrets.h  (same folder) and fill it in.
//  cam_secrets.h is in .gitignore, so your password never goes online.
// =====================================================================
#pragma once

#define WIFI_SSID       "YOUR_WIFI_NAME"
#define WIFI_PASSWORD   "YOUR_WIFI_PASSWORD"

// Fixed IP for the camera. The first 3 numbers must match your router.
// (Upload once, look at the IP the router gives, then pick one ending in 60.)
#define CAM_IP          "192.168.1.60"
#define CAM_GATEWAY     "192.168.1.1"     // your router (usually ends in .1)

// Turn the picture if it is upside down / mirrored (1 = on, 0 = off)
#define CAM_FLIP_VERTICAL  0
#define CAM_MIRROR         0
