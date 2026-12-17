cask "kurocat" do
  version "1.9.0"
  sha256 "9aa6503839d483f752916e0dc06f84ba105a4d2d9b8742df7395fe9b25d9cd63"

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
