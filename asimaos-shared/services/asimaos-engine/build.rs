//! Build-time product choice, as asimaos-update's (its build.rs): the same source builds both
//! editions; which one this build is is decided here, from `ASIMAOS_PRODUCT` (`lts` = Asima OS Cosmic LTS; anything else, including
//! unset, is the Main product). The LTS builder sets ASIMAOS_PRODUCT=lts.

fn main() {
    println!("cargo:rustc-check-cfg=cfg(asimaos_product_lts)");
    println!("cargo:rerun-if-env-changed=ASIMAOS_PRODUCT");
    if std::env::var("ASIMAOS_PRODUCT").as_deref() == Ok("lts") {
        println!("cargo:rustc-cfg=asimaos_product_lts");
    }
}
