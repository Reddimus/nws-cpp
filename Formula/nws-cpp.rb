class NwsCpp < Formula
  desc "C++23 SDK for the National Weather Service API (api.weather.gov)"
  homepage "https://github.com/Reddimus/nws-cpp"
  url "https://github.com/Reddimus/nws-cpp/archive/refs/tags/v0.5.0.tar.gz"
  sha256 "fd8d71765f63e959b32d96a5b35d382f7c047bf89733ef387aaf1a19448e81d3"
  license "MIT"
  head "https://github.com/Reddimus/nws-cpp.git", branch: "main"

  depends_on "cmake" => :build
  depends_on "curl"

  resource "glaze" do
    url "https://github.com/stephenberry/glaze/archive/refs/tags/v9.1.0.tar.gz"
    sha256 "55f8a675397c505f9bee6c160e1c26b0085868f185d04d7a7727531fdbff4bd4"
  end

  def install
    (buildpath/"vendor/glaze").install resource("glaze")

    args = %W[
      -DFETCHCONTENT_SOURCE_DIR_GLAZE=#{buildpath}/vendor/glaze
      -DNWS_BUILD_TESTS=OFF
      -DNWS_BUILD_EXAMPLES=OFF
      -DNWS_BUILD_BENCHMARKS=OFF
      -DNWS_BUILD_FUZZERS=OFF
      -DNWS_BUILD_CLI=OFF
      -DNWS_ENABLE_LTO=OFF
      -DCMAKE_PREFIX_PATH=#{Formula["curl"].opt_prefix}
    ]
    system "cmake", "-S", ".", "-B", "build", *args, *std_cmake_args
    system "cmake", "--build", "build"
    system "cmake", "--install", "build"
  end

  test do
    (testpath/"smoke.cpp").write <<~CPP
      #include <nws/nws.hpp>
      int main() {
        nws::ForecastResponse out;
        return nws::deserialize_forecast_response(R"({"properties":{"periods":[]}})", out) ? 0 : 1;
      }
    CPP
    system ENV.cxx, "-std=c++23", "smoke.cpp",
           "-I#{include}", "-L#{lib}",
           "-lnws_api", "-lnws_models", "-lnws_http", "-lnws_core",
           "-L#{Formula["curl"].opt_lib}", "-lcurl",
           "-o", "smoke"
    system "./smoke"
  end
end
