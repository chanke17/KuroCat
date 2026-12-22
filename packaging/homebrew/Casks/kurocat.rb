cask "kurocat" do
  version "1.10.0"
  sha256 "e73bd87c2dab677e4cf760d37a84b6835ffddb33e6af7204569a155a58bf762a"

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
