extern alias MPDrawing;

using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
using MissionPlanner.GCSViews;
using SkiaSharp;
using GstBitmap = MPDrawing::System.Drawing.Bitmap;

namespace AirSimFixedWing
{
    public sealed class FixedWingVideoBridge : MissionPlanner.Plugin.Plugin
    {
        private readonly object frameLock = new object();
        private long frameCount;
        private Image displayedFrame;
        private bool exiting;
        private bool subscribed;

        public override string Name
        {
            get { return "AirSim Fixed-Wing Video Bridge"; }
        }

        public override string Version
        {
            get { return "1.1"; }
        }

        public override string Author
        {
            get { return "AirSim fixed-wing integration"; }
        }

        [DllImport("libc", EntryPoint = "memcpy")]
        private static extern IntPtr Memcpy(
            IntPtr destination,
            IntPtr source,
            UIntPtr byteCount);

        public override bool Init()
        {
            return true;
        }

        public override bool Loaded()
        {
            var mainWindow = MissionPlanner.MainV2.instance;
            try
            {
                if (mainWindow == null
                    || mainWindow.IsDisposed
                    || !mainWindow.IsHandleCreated)
                {
                    Console.WriteLine(
                        "[FixedWingVideoBridge] MainV2 handle is unavailable");
                    return false;
                }

                // Plugins are loaded from inside MainV2.OnLoad, before Mission
                // Planner installs its own borrowed-GstBuffer HUD callback.
                // Queue this subscription until OnLoad returns so our owned
                // deep-copy handler is registered last and remains the final
                // HUD image for every event.
                mainWindow.BeginInvoke((Action)SubscribeAfterHostHandlers);
                Console.WriteLine(
                    "[FixedWingVideoBridge] HUD subscription scheduled");
                return true;
            }
            catch (InvalidOperationException exception)
            {
                Console.WriteLine(
                    "[FixedWingVideoBridge] unable to schedule HUD subscription: {0}",
                    exception.Message);
                return false;
            }
        }

        public override bool Loop()
        {
            return true;
        }

        public override bool Exit()
        {
            Image owned = null;
            bool removeSubscription = false;
            lock (frameLock)
            {
                exiting = true;
                removeSubscription = subscribed;
                subscribed = false;
                owned = displayedFrame;
                displayedFrame = null;
            }
            if (removeSubscription)
            {
                FlightData.hudGStreamer.OnNewImage -= OnNewImage;
            }
            ClearAndDisposeOwnedFrame(owned);
            return true;
        }

        private void SubscribeAfterHostHandlers()
        {
            lock (frameLock)
            {
                if (exiting || subscribed)
                {
                    return;
                }
                FlightData.hudGStreamer.OnNewImage += OnNewImage;
                subscribed = true;
            }
            Console.WriteLine(
                "[FixedWingVideoBridge] Ubuntu HUD copy bridge ready");
        }

        private void OnNewImage(object sender, GstBitmap source)
        {
            if (source == null)
            {
                DisposeFrameAfterHostClear();
                return;
            }
            if (FlightData.myhud == null)
            {
                return;
            }

            int width = source.Width;
            int height = source.Height;
            int rowBytes = checked(width * 4);
            if (width <= 0 || height <= 0)
            {
                return;
            }

            Bitmap destination = null;
            BitmapData destinationData = null;
            try
            {
                // Mission Planner's GStreamer callback wraps memory owned by
                // the current GstBuffer. The buffer is unmapped immediately
                // after this event returns, so the HUD must retain an owned
                // pixel copy rather than the callback's temporary wrapper.
                var sourceData = source.LockBits(
                    Rectangle.Empty,
                    null,
                    SKColorType.Bgra8888);
                try
                {
                    if (sourceData.Scan0 == IntPtr.Zero
                        || sourceData.Stride < rowBytes)
                    {
                        return;
                    }

                    destination = new Bitmap(
                        width,
                        height,
                        PixelFormat.Format32bppArgb);
                    destinationData = destination.LockBits(
                        new Rectangle(0, 0, width, height),
                        ImageLockMode.WriteOnly,
                        PixelFormat.Format32bppArgb);

                    for (int row = 0; row < height; ++row)
                    {
                        IntPtr sourceRow = IntPtr.Add(
                            sourceData.Scan0,
                            checked(row * sourceData.Stride));
                        IntPtr destinationRow = IntPtr.Add(
                            destinationData.Scan0,
                            checked(row * destinationData.Stride));
                        Memcpy(
                            destinationRow,
                            sourceRow,
                            new UIntPtr((uint)rowBytes));
                    }
                }
                finally
                {
                    source.UnlockBits(sourceData);
                }

                destination.UnlockBits(destinationData);
                destinationData = null;

                if (!DisplayOwnedFrame(destination))
                {
                    return;
                }
                destination = null;

                ++frameCount;
                if (frameCount == 1 || frameCount % 300 == 0)
                {
                    Console.WriteLine(
                        "[FixedWingVideoBridge] copied frame {0} ({1}x{2})",
                        frameCount,
                        width,
                        height);
                }
            }
            catch (Exception exception)
            {
                Console.WriteLine(
                    "[FixedWingVideoBridge] frame copy failed: {0}",
                    exception.Message);
            }
            finally
            {
                if (destinationData != null && destination != null)
                {
                    destination.UnlockBits(destinationData);
                }
                if (destination != null)
                {
                    destination.Dispose();
                }
            }
        }

        private bool DisplayOwnedFrame(Bitmap frame)
        {
            lock (frameLock)
            {
                if (exiting)
                {
                    return false;
                }

                var hud = FlightData.myhud;
                if (hud == null || hud.IsDisposed)
                {
                    return false;
                }

                // Mission Planner's stock callback is deliberately registered
                // before this handler. It replaces the preceding owned frame
                // with its borrowed wrapper and disposes that old frame before
                // this code runs. Never dispose displayedFrame a second time.
                // This final swap is protected by HUD's internal image lock.
                hud.bgimage = frame;
                displayedFrame = frame;
            }

            return true;
        }

        private void DisposeFrameAfterHostClear()
        {
            Image owned = null;
            lock (frameLock)
            {
                owned = displayedFrame;
                displayedFrame = null;
            }
            if (owned != null)
            {
                // The stock null-image path clears HUD.bgimage but does not
                // dispose the previous image, so it remains ours to release.
                owned.Dispose();
            }
        }

        private static void ClearAndDisposeOwnedFrame(Image owned)
        {
            if (owned == null)
            {
                return;
            }

            var hud = FlightData.myhud;
            bool stillDisplayed = false;
            try
            {
                stillDisplayed =
                    hud != null
                    && !hud.IsDisposed
                    && Object.ReferenceEquals(hud.bgimage, owned);
                if (stillDisplayed)
                {
                    hud.bgimage = null;
                }
            }
            catch (InvalidOperationException)
            {
            }
            if (stillDisplayed)
            {
                owned.Dispose();
            }
        }
    }
}
