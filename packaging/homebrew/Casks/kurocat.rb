cask "kurocat" do
  version "1.8.4"
  sha256 "6d4c248eb08f903fe381900098cd1314f0061451c51565d415e6f8e0e61b00d7"

  url "https://github.com/chanke17/KuroCat/releases/download/v#{version}/KuroCat-macOS-universal.zip"
  name "KuroCat"
  desc "Native Swift/CoreGraphics desktop keyboard pet mirroring real-time input"
  homepage "https://kurocat.cc/"

  livecheck do
    url :url
    strategy :github_latest
  end

  depends_on :macos

  app "KuroCat.app"

  zap trash: [
    "~/Library/Application Support/KuroCat",
    "~/Library/LaunchAgents/com.chanke.kurocat.plist",
    "~/Library/Preferences/com.chanke.kurocat.plist",
  ]
end
